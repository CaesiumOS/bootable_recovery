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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include <functional>

#include <android-base/file.h>

#include "adb.h"
#include "adb_io.h"
#include "fuse_sideload.h"

int FuseAdbDataProvider::ReadBlockAlignedData(uint8_t* buffer, uint32_t fetch_size,
                                              uint32_t start_block) const {
  if (!WriteFdFmt(fd_, "%08u", start_block)) {
    fprintf(stderr, "failed to write to adb host: %s\n", strerror(errno));
    return -EIO;
  }

  if (!ReadFdExactly(fd_, buffer, fetch_size)) {
    fprintf(stderr, "failed to read from adb host: %s\n", strerror(errno));
    return -EIO;
  }

  return 0;
}

FuseFileDataProvider::FuseFileDataProvider(const std::string& path, uint32_t block_size) {
  struct stat sb;
  if (stat(path.c_str(), &sb) == -1) {
    fprintf(stderr, "failed to stat %s: %s\n", path.c_str(), strerror(errno));
    return;
  }

  fd_ = open(path.c_str(), O_RDONLY);
  if (fd_ == -1) {
    fprintf(stderr, "failed to open %s: %s\n", path.c_str(), strerror(errno));
    return;
  }
  file_size_ = sb.st_size;
  fuse_block_size_ = block_size;
}

int FuseFileDataProvider::ReadBlockAlignedData(uint8_t* buffer, uint32_t fetch_size,
                                               uint32_t start_block) const {
  uint64_t offset = static_cast<uint64_t>(start_block) * fuse_block_size_;
  if (fetch_size > file_size_ || offset > file_size_ - fetch_size) {
    fprintf(stderr,
            "Out of bound read, start block: %" PRIu32 ", fetch size: %" PRIu32
            ", file size %" PRIu64 "",
            start_block, fetch_size, file_size_);
    return false;
  }

  if (TEMP_FAILURE_RETRY(lseek64(fd_, offset, SEEK_SET)) == -1) {
    fprintf(stderr, "seek on sdcard failed: %s\n", strerror(errno));
    return false;
  }

  if (!android::base::ReadFully(fd_, buffer, fetch_size)) {
    fprintf(stderr, "read on sdcard failed: %s\n", strerror(errno));
    return false;
  }

  return true;
}

int run_adb_fuse(int sfd, uint64_t file_size, uint32_t block_size) {
  FuseAdbDataProvider adb_data_reader(sfd, file_size, block_size);

  provider_vtab vtab;
  vtab.read_block = std::bind(&FuseAdbDataProvider::ReadBlockAlignedData, adb_data_reader,
                              std::placeholders::_2, std::placeholders::_3, std::placeholders::_1);
  // TODO(xunchang) implement a Close() function in FuseDataProvider, then run_fuse_sideload will
  // just need to take a FuseDataProvider pointer.
  vtab.close = [&adb_data_reader]() { WriteFdExactly(adb_data_reader.fd(), "DONEDONE"); };

  return run_fuse_sideload(vtab, file_size, block_size);
}

bool start_sdcard_fuse(const std::string& path, const std::string& mount_point) {
  FuseFileDataProvider file_data_reader(path, 65536);

  if (file_data_reader.fd() == -1) {
    return false;
  }

  provider_vtab vtab;
  vtab.read_block = std::bind(&FuseFileDataProvider::ReadBlockAlignedData, file_data_reader,
                              std::placeholders::_2, std::placeholders::_3, std::placeholders::_1);
  vtab.close = [&file_data_reader]() { close(file_data_reader.fd()); };

  // The installation process expects to find the sdcard unmounted. Unmount it with MNT_DETACH so
  // that our open file continues to work but new references see it as unmounted.
  umount2("/sdcard", MNT_DETACH);

  return run_fuse_sideload(vtab, file_data_reader.file_size(), file_data_reader.fuse_block_size(),
                           mount_point.c_str()) == 0;
}
