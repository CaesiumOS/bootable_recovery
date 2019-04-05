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

// TODO(xunchang) updates an error code
using CommandFunction = std::function<int()>;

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

int WaitAndInstallPackage(const std::atomic<bool>& listening, bool* wipe_cache, RecoveryUI* ui) {
  // How long (in seconds) we wait for the host to start sending us a package, before timing out.
  static constexpr int ADB_INSTALL_TIMEOUT = 300;

  int result = INSTALL_ERROR;
  for (int i = 0; i < ADB_INSTALL_TIMEOUT && listening; ++i) {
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
    result = install_package(FUSE_SIDELOAD_HOST_PATHNAME, wipe_cache, false, 0, ui);
    break;
  }

  struct stat st;
  stat(FUSE_SIDELOAD_HOST_EXIT_PATHNAME, &st);
  return result;
}

void ListenForMinadbdCommands(android::base::unique_fd&& fd, const std::atomic<bool>& listening,
                              const std::map<MinadbdCommands, CommandFunction>& command_map,
                              MinadbdErrorCode* error_code, int* result) {
  while (listening) {
    char buffer[8];
    if (!android::base::ReadFully(fd, buffer, 8)) {
      PLOG(ERROR) << "Failed to read message from minadbd";
      *error_code = MinadbdErrorCode::kSocketIOError;
      *result = INSTALL_ERROR;
      return;
    }

    std::string message(buffer, buffer + 8);
    if (android::base::StartsWith(message, "error: ")) {
      LOG(ERROR) << "Received error message from minadbd";
      // set error code
      *result = INSTALL_ERROR;
      return;
    }

    auto command_type = ParseMinadbdCommands(message);
    if (command_map.find(command_type) == command_map.end()) {
      LOG(ERROR) << "Unsupported command_type " << message;
      *error_code = MinadbdErrorCode::kUnsupportedCommandError;
      *result = INSTALL_ERROR;
      return;
    }

    const auto& command_func = command_map.at(command_type);
    if (command_func() != 0) {
      LOG(ERROR) << "Failed to execute command " << static_cast<int>(command_type);
      // TODO(xunchang) send error code
      if (!android::base::WriteFully(fd, "error: 1", 8)) {
        PLOG(ERROR) << "Failed to write message to minadbd";
      }
      *result = INSTALL_ERROR;
      return;
    }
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

  android::base::unique_fd recovery_socket;
  android::base::unique_fd minadbd_socket;

  if (!android::base::Socketpair(AF_UNIX, SOCK_STREAM, 0, &recovery_socket, &minadbd_socket)) {
    LOG(ERROR) << "Failed to create socket";
    return INSTALL_ERROR;
  }

  signal(SIGPIPE, SIG_IGN);

  CHECK(wipe_cache);

  pid_t child;
  if ((child = fork()) == 0) {
    recovery_socket.reset();
    execl("/system/bin/recovery", "recovery", "--adbd",
          std::to_string(minadbd_socket.release()).c_str(), nullptr);
    // minadbd_main(minadbd_socket.release());

    _exit(EXIT_FAILURE);
  }

  if (!SetUsbConfig("sideload")) {
    LOG(ERROR) << "Failed to set usb config to sideload";
    return INSTALL_ERROR;
  }

  minadbd_socket.reset();

  // FUSE_SIDELOAD_HOST_PATHNAME will start to exist once the host connects and starts serving a
  // package. Poll for its appearance. (Note that inotify doesn't work with FUSE.)
  int result = INSTALL_ERROR;
  MinadbdErrorCode error_code = MinadbdErrorCode::kNoError;

  std::atomic<bool> listening = true;
  std::map<MinadbdCommands, CommandFunction> command_map{
    { MinadbdCommands::kInstall,
      std::bind(&WaitAndInstallPackage, std::ref(listening), wipe_cache, ui) },
  };
  std::thread listen_thread(ListenForMinadbdCommands, std::move(recovery_socket),
                            std::ref(listening), std::ref(command_map), &error_code, &result);

  int status;
  waitpid(child, &status, 0);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    if (!WIFSIGNALED(status)) {
      ui->Print("\n(adbd status %d)\n", WEXITSTATUS(status));
    }
  }

  listening = false;
  listen_thread.join();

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

  return result;
}
