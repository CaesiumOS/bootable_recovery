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

#ifndef __FUSE_PROVIDER_H
#define __FUSE_PROVIDER_H

#include <stdint.h>

#include <string>

class FuseDataReader {
 public:
  explicit FuseDataReader() = default;

  FuseDataReader(int fd, uint64_t file_size, uint32_t block_size)
      : fd_(fd), file_size_(file_size), fuse_block_size_(block_size) {}

  virtual ~FuseDataReader() = default;

  int fd() const {
    return fd_;
  }

  uint64_t file_size() const {
    return file_size_;
  }

  uint32_t fuse_block_size() const {
    return fuse_block_size_;
  }

  virtual int ReadBLockAlignedData(uint32_t start_block, uint8_t* buffer,
                                   uint32_t fetch_size) const = 0;

 protected:
  int fd_ = -1;
  uint64_t file_size_ = 0;
  uint32_t fuse_block_size_ = 0;
};

class FuseAdbDataReader : public FuseDataReader {
 public:
  FuseAdbDataReader(int fd, uint64_t file_size, uint32_t block_size)
      : FuseDataReader(fd, file_size, block_size) {}

  int ReadBLockAlignedData(uint32_t start_block, uint8_t* buffer,
                           uint32_t fetch_size) const override;
};

class FuseFileDataReader : public FuseDataReader {
 public:
  FuseFileDataReader(int fd, uint64_t file_size, uint32_t block_size)
      : FuseDataReader(fd, file_size, block_size) {}

  FuseFileDataReader(const std::string& path, uint32_t block_size);

  int ReadBLockAlignedData(uint32_t start_block, uint8_t* buffer,
                           uint32_t fetch_size) const override;
};

int run_adb_fuse(int sfd, uint64_t file_size, uint32_t block_size);

bool start_sdcard_fuse(const std::string& path, const std::string& mount_point);

#endif
