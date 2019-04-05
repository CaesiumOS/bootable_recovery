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
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <android-base/file.h>
#include <android-base/logging.h>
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

MinadbdCommands ParseMinadbdCommands(const std::string& message) {
  if (message == kMinadbdInstallCommand) {
    return MinadbdCommands::kInstall;
  }

  return MinadbdCommands::kNone;
}

static bool WriteStatusToFd(int fd, MinadbdCommandStatus status) {
  std::string message = kMinadbdErrorCodePrefix + std::to_string(static_cast<int>(status));
  if (message.size() != kMinadbdMesageSize) {
    LOG(ERROR) << "Unexpected message size " << message;
  }
  if (!android::base::WriteFully(fd, message.c_str(), kMinadbdMesageSize)) {
    PLOG(ERROR) << "Failed to write message " << message;
    return false;
  }
  return true;
}

bool AdbInstallPackageHandler(const std::atomic<bool>& listening, bool* wipe_cache, RecoveryUI* ui,
                              int* result) {
  // How long (in seconds) we wait for the host to start sending us a package, before timing out.
  static constexpr int ADB_INSTALL_TIMEOUT = 300;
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

void ListenAndExecuteMinadbdCommands(
    android::base::unique_fd&& fd, const std::atomic<bool>& listening,
    const std::map<MinadbdCommands, CommandFunction>& command_map) {
  while (listening) {
    char buffer[8];
    if (!android::base::ReadFully(fd, buffer, 8)) {
      PLOG(ERROR) << "Failed to read message from minadbd";
      return;
    }

    std::string message(buffer, buffer + 8);
    if (message == kMinadbdExitCommand) {
      LOG(INFO) << "Exit listening minadbd commands";
      return;
    }

    if (android::base::StartsWith(message, kMinadbdErrorCodePrefix)) {
      LOG(ERROR) << "Received error message from minadbd, error code: "
                 << static_cast<int>(message[kMinadbdMesageSize - 1]);
      continue;
    }

    auto command_type = ParseMinadbdCommands(message);
    if (command_map.find(command_type) == command_map.end()) {
      LOG(ERROR) << "Unsupported command: " << message;
      WriteStatusToFd(fd, MinadbdCommandStatus::kFailure);
      continue;
    }

    const auto& command_func = command_map.at(command_type);
    if (!command_func(listening)) {
      LOG(ERROR) << "Failed to execute command " << static_cast<int>(command_type);
      // TODO(xunchang) propagate and send the cause code
      WriteStatusToFd(fd, MinadbdCommandStatus::kSuccess);
    }
    WriteStatusToFd(fd, MinadbdCommandStatus::kFailure);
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
    execl("/system/bin/recovery", "recovery", "--adbd", "--socket_fd",
          std::to_string(minadbd_socket.release()).c_str(), nullptr);

    _exit(EXIT_FAILURE);
  }

  minadbd_socket.reset();

  std::thread listen_thread(ListenAndExecuteMinadbdCommands, std::move(recovery_socket),
                            std::ref(listening), std::ref(command_map));

  int status;
  waitpid(child, &status, 0);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    if (!WIFSIGNALED(status)) {
      LOG(ERROR) << "\n(adbd status )" << WEXITSTATUS(status);
    }
  }

  // Waits for the listening thread to finish.
  listening = false;
  if (listen_thread.joinable()) {
    listen_thread.join();
  }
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
