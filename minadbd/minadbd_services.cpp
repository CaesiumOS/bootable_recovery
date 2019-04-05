/*
 * Copyright (C) 2007 The Android Open Source Project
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

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/stringprintf.h>

#include "adb.h"
#include "adb_unique_fd.h"
#include "fdevent.h"
#include "services.h"
#include "sysdeps.h"

#include "fuse_adb_provider.h"
#include "fuse_sideload.h"
#include "minadbd_socket.h"
#include "otautil/error_code.h"
#include "otautil/minadbd_types.h"

static bool WriteErrorCodeToFd(int fd, MinadbdErrorCode error_code) {
  std::string message = kMinadbdErrorCodePrefix + static_cast<char>(error_code);
  if (message.size() != kMinadbdMesageSize) {
    LOG(ERROR) << "Unexpected message size " << message;
  }
  return android::base::WriteFully(fd, message.c_str(), kMinadbdMesageSize);
}

static void sideload_host_service(unique_fd sfd, const std::string& args) {
  int64_t file_size;
  int block_size;
  if ((sscanf(args.c_str(), "%" SCNd64 ":%d", &file_size, &block_size) != 2) || file_size <= 0 ||
      block_size <= 0) {
    printf("bad sideload-host arguments: %s\n", args.c_str());

    WriteErrorCodeToFd(minadbd_socket, MinadbdErrorCode::kPackageSizeError);
    exit(1);
  }

  printf("sideload-host file size %" PRId64 " block size %d\n", file_size, block_size);

  if (!android::base::WriteFully(minadbd_socket, kMinadbdInstallCommand, kMinadbdMesageSize)) {
    PLOG(ERROR) << "Minadbd: Failed to write " << kMinadbdInstallCommand << " to socket";
    exit(1);
  }

  auto adb_data_reader =
      std::make_unique<FuseAdbDataProvider>(std::move(sfd), file_size, block_size);
  int result = run_fuse_sideload(std::move(adb_data_reader));

  char buffer[8];
  if (!android::base::ReadFully(minadbd_socket, buffer, 8)) {
    PLOG(ERROR) << "Minadbd: Failed to response message from socket";
    exit(1);
  }
  LOG(INFO) << "message received: '" << std::string(buffer, buffer + 8) << "'";

  LOG(INFO) << "sideload_host finished";
  exit(result == 0 ? 0 : 1);
}

unique_fd daemon_service_to_fd(std::string_view name, atransport* /* transport */) {
  if (name.starts_with("sideload:")) {
    // This exit status causes recovery to print a special error message saying to use a newer adb
    // (that supports sideload-host).
    WriteErrorCodeToFd(minadbd_socket, MinadbdErrorCode::kAdbVersionError);
    exit(3);
  } else if (name.starts_with("sideload-host:")) {
    std::string arg(name.substr(strlen("sideload-host:")));
    return create_service_thread("sideload-host",
                                 std::bind(sideload_host_service, std::placeholders::_1, arg));
  }
  return unique_fd{};
}
