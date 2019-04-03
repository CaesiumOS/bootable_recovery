/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include <stdint.h>
#include <getopt.h>
#include <sys/mount.h>
#include <unistd.h>

#include <string>

#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>

#include "minadbd/fuse_adb_provider.h"
#include "fuse_sideload.h"
#include "install/types.h"

static FuseInstallType ParseFuseInstallType(const std::string& type) {
  if (android::base::EqualsIgnoreCase(type, "adbd")) {
    return FuseInstallType::ADBD;
  } else if (android::base::EqualsIgnoreCase(type, "file")) {
    return FuseInstallType::FILE;
  }
  return FuseInstallType::NONE;
}

static constexpr struct option OPTIONS[] = {
    { "file_size", required_argument, nullptr, 0 },
    { "fuse_block_size", required_argument, nullptr, 0 },
    { "package_fd", required_argument, nullptr, 0 },
    { "path", required_argument, nullptr, 0 },
    { "type", required_argument, nullptr, 0 },
    { nullptr, 0, nullptr, 0 },
};

int main(int argc, char** argv) {
  android::base::InitLogging(argv, &android::base::KernelLogger);


  auto install_type = FuseInstallType::NONE;
  std::string path;
  uint64_t file_size = 0;
  uint32_t fuse_block_size = 0;
  android::base::unique_fd package_fd{};

  int opt;
  int option_index;
  optind = 0;
  while ((opt = getopt_long(argc, argv, "", OPTIONS, &option_index)) != -1) {
    if (opt != 0) {
      LOG(ERROR) << "Unexpected opt: " << opt;
      return 1;
    }

    std::string opt_name = OPTIONS[option_index].name;
    if (opt_name == "path") {
      path = optarg;
    } else if (opt_name == "package_fd") {
      int parsed_fd;
      if(!android::base::ParseInt(optarg, &parsed_fd)) {
        LOG(ERROR) << "Failed to parse package parsed_fd " << optarg;
        return 1;
      }
      if (fcntl(parsed_fd, F_GETFL) == -1) {
        PLOG(ERROR) << "Invalid file descriptor " << optarg;
        return 1;
      }
      LOG(ERROR) << "package fd " << parsed_fd;
      package_fd.reset(parsed_fd);
    } else if (opt_name == "file_size") {
      if (!android::base::ParseUint(optarg, &file_size)) {
        LOG(ERROR) << "Failed to parse file size: " << optarg;
        return 1;
      }
    } else if (opt_name == "fuse_block_size") {
       if (!android::base::ParseUint(optarg, &fuse_block_size)) {
         LOG(ERROR) << "Failed to parse fuse block size: " << optarg;
         return 1;
       }
    } else if (opt_name == "type") {
      install_type = ParseFuseInstallType(optarg);
      if (install_type == FuseInstallType::NONE) {
        LOG(ERROR) << "Invalid fuse install type " << optarg;
        return 1;
      }
    } else {
      LOG(ERROR) << "Unrecognized argument ";
      return 1;
    }
  }

  if (file_size == 0 || fuse_block_size == 0) {
    LOG(ERROR) << "Invalid size argument file size: " << file_size << " fuse_block_size " << fuse_block_size;
    return 1;
  }

  if (install_type == FuseInstallType::ADBD) {
    if (package_fd == -1) {
      LOG(ERROR) << "Invalid package fd";
      return 1;
    }

    auto adb_data_reader =
        std::make_unique<FuseAdbDataProvider>(std::move(package_fd), file_size, fuse_block_size);
    int result = run_fuse_sideload(std::move(adb_data_reader));

    LOG(INFO) << "Sideload_host finished";
    return result;
  } else if (install_type == FuseInstallType::FILE) {
    if (path.empty()) {
      LOG(ERROR) << "Package path can not be empty.";
      return 1;
    }

    auto file_data_reader = std::make_unique<FuseFileDataProvider>(path, 65536);
    if (!file_data_reader->Valid()) {
      return 1;
    }

    // The installation process expects to find the sdcard unmounted. Unmount it with MNT_DETACH so
    // that our open file continues to work but new references see it as unmounted.
    if (android::base::StartsWith(path, "/sdcard")) {
      umount2("/sdcard", MNT_DETACH);
    }
    return run_fuse_sideload(std::move(file_data_reader));
  }

  LOG(ERROR) << "Unsupported install type" << static_cast<int>(install_type);
  return 1;
}


