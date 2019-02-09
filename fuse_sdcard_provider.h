/*
 * Copyright (C) 2014 The Android Open Source Project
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

#ifndef __FUSE_SDCARD_PROVIDER_H
#define __FUSE_SDCARD_PROVIDER_H

#include <string>

#include "fuse_sideload.h"
#include "otautil/rangeset.h"

class FileData {
 public:
  int fd_;  // the underlying sdcard file

  uint64_t file_size_;
  uint32_t block_size_;

  FileData(const std::string& path, uint32_t block_size);

  explicit operator bool() const {
    return fd_ != -1 && block_size_ > 0 && file_size_ > 0;
  }

  int Read(uint32_t start_block, uint8_t* buffer, uint32_t fetch_size);
};

class BlockMapData {
 public:
  int fd_;  // the underlying fd

  uint32_t block_size_;
  uint64_t file_size_;
  RangeSet ranges_;

  BlockMapData();

  BlockMapData(int fd, uint32_t block_size, uint64_t file_size, const RangeSet& ranges);

  explicit operator bool() const {
    return fd_ != -1 && block_size_ > 0 && file_size_ > 0 && static_cast<bool>(ranges_);
  }

  std::vector<std::pair<uint64_t, uint64_t>> ConstructReadRanges(uint32_t block,
                                                                 uint32_t fetch_size) const;

  int Read(uint32_t start_block, uint8_t* buffer, uint32_t fetch_size) const;

  static BlockMapData ParseBlockMap(const std::string& block_map);
};

bool start_file_read_fuse(const std::string& path,
                          const std::string& mount_point = FUSE_SIDELOAD_HOST_MOUNTPOINT);

bool start_installation_fuse(const std::string& path, const std::string& mount_point);

int StartFuseAndInstallPackage(
    const std::string& file_path, const std::string& mount_point, int time_out,
    const std::function<bool(const std::string&, const std::string&)>& fuse_starter,
    const std::function<int(const std::string&)>& install_function);

#endif
