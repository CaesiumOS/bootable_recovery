/*
 * Copyright (C) 2012 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "install/adb_install.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/memory.h>
#include <android-base/properties.h>
#include <android-base/strings.h>

#include "fuse_sideload.h"
#include "install/install.h"
#include "otautil/error_code.h"
#include "otautil/minadbd_types.h"
#include "recovery_ui/ui.h"

using CommandFunction = std::function<bool(const std::atomic<bool>& listening)>;

static bool SetUsbConfig(const std::string& state) {
  android::base::SetProperty("sys.usb.config", state);
  return android::base::WaitForProperty("sys.usb.state", state);
}

// Parses the minadbd command inside |message|. Returns false if the message has an unexpected
// format.
static bool ParseMinadbdCommands(const std::string& message, MinadbdCommands* cmd) {
  *cmd = MinadbdCommands::kNone;
  if (!android::base::StartsWith(message, kMinadbdCommandPrefix)) {
    LOG(ERROR) << "Failed to parse command in message " << message;
    return false;
  }

  auto cmd_code_string = message.substr(strlen(kMinadbdCommandPrefix));
  *cmd = android::base::get_unaligned<MinadbdCommands>(cmd_code_string.c_str());
  if (*cmd > MinadbdCommands::kNone) {
    LOG(WARNING) << "Unsupported command code: " << static_cast<unsigned int>(*cmd);
    *cmd = MinadbdCommands::kNone;
  }

  return true;
}

static bool WriteStatusToFd(int fd, MinadbdCommandStatus status) {
  const size_t status_prefix_size = sizeof(kMinadbdStatusPrefix) - 1;
  static_assert(kMinadbdMessageSize == status_prefix_size + sizeof(status), "");
  char message[kMinadbdMessageSize];
  memcpy(message, kMinadbdStatusPrefix, status_prefix_size);
  android::base::put_unaligned(message + status_prefix_size, status);

  if (!android::base::WriteFully(fd, message, kMinadbdMessageSize)) {
    PLOG(ERROR) << "Failed to write message " << message;
    return false;
  }
  return true;
}

static bool AdbInstallPackageHandler(const std::atomic<bool>& listening, bool* wipe_cache,
                                     RecoveryUI* ui, int* result) {
  // How long (in seconds) we wait for the package path to be ready. It doesn't need to be too long
  // because The minadbd has already issued an install command.
  constexpr int ADB_INSTALL_TIMEOUT = 30;
  *result = INSTALL_ERROR;
  for (int i = 0; i < ADB_INSTALL_TIMEOUT && listening; ++i) {
    // FUSE_SIDELOAD_HOST_PATHNAME will start to exist once the host connects and starts serving a
    // package. Poll for its appearance. (Note that inotify doesn't work with FUSE.)
    struct stat st;
    if (stat(FUSE_SIDELOAD_HOST_PATHNAME, &st) != 0) {
      if (errno == ENOENT && i < ADB_INSTALL_TIMEOUT - 1) {
        sleep(1);
        continue;
      } else {
        // TODO(xunchang) handle the other errno
        ui->Print("\nTimed out waiting for package.\n\n");
        break;
      }
    }
    *result = install_package(FUSE_SIDELOAD_HOST_PATHNAME, wipe_cache, false, 0, ui);
    break;
  }

  struct stat st;
  stat(FUSE_SIDELOAD_HOST_EXIT_PATHNAME, &st);
  return *result == INSTALL_SUCCESS;
}

static void HandleMessageFromMinadbd(
    int socket_fd, const std::atomic<bool>& listening,
    const std::map<MinadbdCommands, CommandFunction>& command_map) {
  char buffer[kMinadbdMessageSize];
  if (!android::base::ReadFully(socket_fd, buffer, kMinadbdMessageSize)) {
    PLOG(ERROR) << "Failed to read message from minadbd";
    return;
  }

  std::string message(buffer, buffer + kMinadbdMessageSize);
  MinadbdCommands command_type = MinadbdCommands::kNone;
  if (!ParseMinadbdCommands(message, &command_type)) {
    return;
  }
  if (command_type == MinadbdCommands::kNone ||
      command_map.find(command_type) == command_map.end()) {
    LOG(ERROR) << "Unsupported command: "
               << android::base::get_unaligned<unsigned int>(
                      message.substr(strlen(kMinadbdCommandPrefix)).c_str());
    WriteStatusToFd(socket_fd, MinadbdCommandStatus::kFailure);
    return;
  }

  const auto& command_func = command_map.at(command_type);
  if (!command_func(listening)) {
    LOG(ERROR) << "Failed to execute command " << static_cast<unsigned int>(command_type);
    // TODO(xunchang) propagate and send the cause code
    WriteStatusToFd(socket_fd, MinadbdCommandStatus::kFailure);
    return;
  }
  WriteStatusToFd(socket_fd, MinadbdCommandStatus::kSuccess);
}

static void ListenAndExecuteMinadbdCommands(
    android::base::unique_fd&& socket_fd, const std::atomic<bool>& listening,
    const std::map<MinadbdCommands, CommandFunction>& command_map) {
  constexpr int EPOLL_MAX_EVENTS = 10;
  // Set the timeout to be 300s when waiting for minadbd commands.
  constexpr int TIMEOUT_MILLIS = 300 * 1000;

  android::base::unique_fd epoll_fd(epoll_create1(0));
  if (epoll_fd == -1) {
    PLOG(ERROR) << "Failed to create epoll";
    return;
  }
  struct epoll_event ev = {};
  ev.events = EPOLLIN;
  ev.data.fd = socket_fd.get();
  struct epoll_event events[EPOLL_MAX_EVENTS];
  if (epoll_ctl(epoll_fd.get(), EPOLL_CTL_ADD, socket_fd.get(), &ev) == -1) {
    PLOG(ERROR) << "Failed to add socket fd to epoll";
    return;
  }

  while (listening) {
    int event_count = epoll_wait(epoll_fd.get(), events, EPOLL_MAX_EVENTS, TIMEOUT_MILLIS);
    if (event_count == -1) {
      PLOG(ERROR) << "Failed to wait for epoll events";
      return;
    }
    if (event_count == 0) {
      LOG(WARNING) << "Timeout waiting for messages from minadbd";
      return;
    }

    for (int n = 0; n < EPOLL_MAX_EVENTS; n++) {
      if (events[n].data.fd != socket_fd.get()) {
        continue;
      }
      if (events[n].events & EPOLLHUP) {
        LOG(INFO) << "Socket has been closed";
        return;
      }
      HandleMessageFromMinadbd(socket_fd.get(), listening, command_map);
    }
  }
}

// Recovery starts minadbd service as a child process, and spawns another thread to listen for the
// message from minadbd through a socket pair. Here is an example to execute one command from adb
// host.
//  a. recovery                    b. listener thread               c. minadbd service
//
//  a1. create socket pair
//  a2. fork minadbd service
//                                                                c3. wait for the adb commands
//                                                                    from host
//                                                                c4. After receiving host commands:
//                                                                  1) set up pre-condition (i.e.
//                                                                     start fuse for adb sideload)
//                                                                  2) issue command through
//                                                                     socket.
//                                                                  3) wait for result
//  a5. start listener thread
//                               b6. listen for message from
//                                   minadbd in a loop.
//                               b7. After receiving a minadbd
//                                   command from socket
//                                 1) execute the command function
//                                 2) send the result back to
//                                    minadbd
//  ......
//                                                                 c8. exit upon receiving the
//                                                                     result
//  a9. wait for minadbd to
//      exit
// a10. set |listening| to false,
//      wait for listener thread
//      to exit.
//                               b10. exit the listening loop
//
static void CreateMinadbdServiceAndExecuteCommands(
    const std::map<MinadbdCommands, CommandFunction>& command_map) {
  signal(SIGPIPE, SIG_IGN);

  android::base::unique_fd recovery_socket;
  android::base::unique_fd minadbd_socket;
  if (!android::base::Socketpair(AF_UNIX, SOCK_STREAM, 0, &recovery_socket, &minadbd_socket)) {
    LOG(ERROR) << "Failed to create socket";
    return;
  }

  std::atomic<bool> listening = true;

  pid_t child = fork();
  if (child == -1) {
    PLOG(ERROR) << "Failed to fork child process";
    return;
  }
  if (child == 0) {
    recovery_socket.reset();
    execl("/system/bin/minadbd", "minadbd", "--socket_fd",
          std::to_string(minadbd_socket.release()).c_str(), nullptr);

    _exit(EXIT_FAILURE);
  }

  minadbd_socket.reset();

  std::thread listen_thread(ListenAndExecuteMinadbdCommands, std::move(recovery_socket),
                            std::ref(listening), std::ref(command_map));

  int status;
  waitpid(child, &status, 0);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    if (WEXITSTATUS(status) == MinadbdErrorCode::kMinadbdAdbVersionError) {
      LOG(ERROR) << "\nYou need adb 1.0.32 or newer to sideload\nto this device.\n";
    } else if (!WIFSIGNALED(status)) {
      LOG(ERROR) << "\n(adbd status )" << WEXITSTATUS(status);
    }
  }

  // Waits for the listening thread to finish.
  listening = false;
  if (listen_thread.joinable()) {
    listen_thread.join();
  }

  signal(SIGPIPE, SIG_DFL);
}

int apply_from_adb(bool* wipe_cache, RecoveryUI* ui) {
  // Save the usb state to restore after the sideload operation.
  std::string usb_state = android::base::GetProperty("sys.usb.state", "none");
  // Clean up state and stop adbd.
  if (usb_state != "none" && !SetUsbConfig("none")) {
    LOG(ERROR) << "Failed to clear USB config";
    return INSTALL_ERROR;
  }

  ui->Print(
      "\n\nNow send the package you want to apply\n"
      "to the device with \"adb sideload <filename>\"...\n");

  if (!SetUsbConfig("sideload")) {
    LOG(ERROR) << "Failed to set usb config to sideload";
    return INSTALL_ERROR;
  }

  int install_result = INSTALL_ERROR;
  std::map<MinadbdCommands, CommandFunction> command_map{
    { MinadbdCommands::kInstall, std::bind(&AdbInstallPackageHandler, std::placeholders::_1,
                                           wipe_cache, ui, &install_result) },
  };

  CreateMinadbdServiceAndExecuteCommands(command_map);

  // Clean up before switching to the older state, for example setting the state
  // to none sets sys/class/android_usb/android0/enable to 0.
  if (!SetUsbConfig("none")) {
    LOG(ERROR) << "Failed to clear USB config";
  }

  if (usb_state != "none") {
    if (!SetUsbConfig(usb_state)) {
      LOG(ERROR) << "Failed to set USB config to " << usb_state;
    }
  }

  return install_result;
}
