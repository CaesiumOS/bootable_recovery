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

#include "fuse_provider.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <functional>
#include <iostream>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/strings.h>

#include "fuse_sideload.h"
#include "otautil/sysutil.h"

FuseFileDataProvider::FuseFileDataProvider(const std::string& path, uint32_t block_size) {
  struct stat sb;
  if (stat(path.c_str(), &sb) == -1) {
    fprintf(stderr, "failed to stat %s: %s\n", path.c_str(), strerror(errno));
    return;
  }

  fd_.reset(open(path.c_str(), O_RDONLY));
  if (fd_ == -1) {
    fprintf(stderr, "failed to open %s: %s\n", path.c_str(), strerror(errno));
    return;
  }
  file_size_ = sb.st_size;
  fuse_block_size_ = block_size;
}

bool FuseFileDataProvider::ReadBlockAlignedData(uint8_t* buffer, uint32_t fetch_size,
                                                uint32_t start_block) const {
  uint64_t offset = static_cast<uint64_t>(start_block) * fuse_block_size_;
  if (fetch_size > file_size_ || offset > file_size_ - fetch_size) {
    fprintf(stderr,
            "Out of bound read, start block: %" PRIu32 ", fetch size: %" PRIu32
            ", file size %" PRIu64 "\n",
            start_block, fetch_size, file_size_);
    return false;
  }

  if (!android::base::ReadFullyAtOffset(fd_, buffer, fetch_size, offset)) {
    fprintf(stderr, "Failed to read fetch size: %" PRIu32 " bytes data at offset %" PRIu64 ": %s\n",
            fetch_size, offset, strerror(errno));
    return false;
  }

  return true;
}

void FuseFileDataProvider::Close() {
  fd_.reset();
}

FuseBlockDataProvider::FuseBlockDataProvider(uint64_t file_size, uint32_t fuse_block_size,
                                             android::base::unique_fd&& fd,
                                             uint32_t source_block_size, RangeSet ranges)
    : FuseDataProvider(file_size, fuse_block_size),
      fd_(std::move(fd)),
      source_block_size_(source_block_size),
      ranges_(std::move(ranges)) {}

std::vector<std::pair<uint64_t, uint64_t>> FuseBlockDataProvider::GetRangesToRead(
    uint64_t offset, uint32_t fetch_size) const {
  if (fetch_size > file_size_ || offset > file_size_ - fetch_size) {
    LOG(ERROR) << "Out of bound read, offset: " << offset << ", fetch size: " << fetch_size
               << ", file size " << file_size_;
    return {};
  }

  std::vector<std::pair<uint64_t, uint64_t>> result;
  uint64_t bytes_visited = 0;
  for (const auto& [range_start, range_end] : ranges_) {
    uint64_t bytes_in_range = (range_end - range_start) * source_block_size_;
    // Linear search to skip the ranges until we have more bytes than offset.
    if (bytes_visited + bytes_in_range <= offset) {
      bytes_visited += bytes_in_range;
      continue;
    }

    uint64_t start = range_start * source_block_size_;
    // We have found the first block range to read, trim the heading bytes.
    if (bytes_visited < offset) {
      start += offset - bytes_visited;
    }

    uint64_t end = range_end * source_block_size_;
    // Trim the trailing bytes if the last range has more bytes than file size; and return the
    // result.
    if (bytes_visited + bytes_in_range >= offset + fetch_size) {
      end -= (bytes_visited + bytes_in_range) - (offset + fetch_size);
      result.emplace_back(start, end);

      return result;
    }

    result.emplace_back(start, end);
    bytes_visited += bytes_in_range;
  }

  LOG(ERROR) << "Failed to construct byte ranges to read, offset: " << offset
             << ", fetch size: " << fetch_size << " file size: " << file_size_;
  return {};
}

bool FuseBlockDataProvider::ReadAtOffset(uint8_t* buffer, uint32_t fetch_size,
                                         uint64_t offset) const {
  auto read_ranges = GetRangesToRead(offset, fetch_size);
  if (read_ranges.empty()) {
    return false;
  }

  uint8_t* next_out = buffer;
  for (const auto& [start, end] : read_ranges) {
    if (!android::base::ReadFullyAtOffset(fd_, next_out, end - start, start)) {
      PLOG(ERROR) << "Failed to read %" << end - start << " bytes at offset " << start;
      return false;
    }

    next_out += end - start;
  }
  return true;
}

bool FuseBlockDataProvider::ReadBlockAlignedData(uint8_t* buffer, uint32_t fetch_size,
                                                 uint32_t start_block) const {
  uint64_t offset = static_cast<uint64_t>(start_block) * fuse_block_size_;
  return ReadAtOffset(buffer, fetch_size, offset);
}

std::unique_ptr<FuseBlockDataProvider> FuseBlockDataProvider::CreateFromBlockMap(
    const std::string& block_map_path, uint32_t fuse_block_size) {
  auto block_map = BlockMapData::ParseBlockMapFile(block_map_path);
  if (!block_map) {
    return nullptr;
  }

  android::base::unique_fd fd(TEMP_FAILURE_RETRY(open(block_map.path().c_str(), O_RDONLY)));
  if (fd == -1) {
    PLOG(ERROR) << "Failed to open " << block_map.path();
    return nullptr;
  }

  return std::make_unique<FuseBlockDataProvider>(block_map.file_size(), fuse_block_size,
                                                 std::move(fd), block_map.block_size(),
                                                 block_map.block_ranges());
}

void FuseBlockDataProvider::Close() {
  fd_.reset();
}
