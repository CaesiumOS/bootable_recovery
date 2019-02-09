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

#include "fuse_sdcard_provider.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <functional>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>

#include "fuse_sideload.h"
#include "install.h"

FileDataReader::FileDataReader(const std::string& path, uint32_t block_size) {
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
  block_size_ = block_size;
}

int FileDataReader::Read(uint32_t start_block, uint8_t* buffer, uint32_t fetch_size) const {
  uint64_t offset = static_cast<uint64_t>(start_block) * block_size_;
  return ReadFromOffset(offset, buffer, fetch_size) ? 0 : -EIO;
}

bool FileDataReader::ReadFromOffset(uint64_t offset, uint8_t* buffer, uint64_t fetch_size) const {
  if (fetch_size > file_size_ || offset > file_size_ - fetch_size) {
    LOG(ERROR) << "Out of bound read, offset: " << offset << ", fetch size: " << fetch_size
               << ", file size: " << file_size_;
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

BlockMapDataReader::BlockMapDataReader(int fd, uint32_t block_size, uint64_t file_size,
                                       const RangeSet& ranges)
    : FuseDataReaderBase(fd, block_size, file_size), ranges_(ranges) {}

std::unique_ptr<BlockMapDataReader> BlockMapDataReader::ParseBlockMap(const std::string& filename) {
  std::string content;
  if (!android::base::ReadFileToString(filename, &content)) {
    PLOG(ERROR) << "Failed to read " << filename;
    return {};
  }

  std::vector<std::string> lines = android::base::Split(android::base::Trim(content), "\n");
  if (lines.size() < 4) {
    LOG(ERROR) << "Block map file is too short: " << lines.size();
    return {};
  }

  // TODO(xunchang) Right now, the max package size supported is 4GB due to the upper limit of
  // size_t in ILP32. We will change the type to uint64_t.
  size_t size;
  size_t blksize;
  if (sscanf(lines[1].c_str(), "%zu %zu", &size, &blksize) != 2) {
    LOG(ERROR) << "Failed to parse file size and block size: " << lines[1];
    return {};
  }

  size_t range_count;
  if (sscanf(lines[2].c_str(), "%zu", &range_count) != 1) {
    LOG(ERROR) << "Failed to parse block map header: " << lines[2];
    return {};
  }

  size_t blocks;
  if (blksize != 0) {
    blocks = ((size - 1) / blksize) + 1;
  }
  if (size == 0 || blksize == 0 || blocks > SIZE_MAX / blksize || range_count == 0 ||
      lines.size() != 3 + range_count) {
    LOG(ERROR) << "Invalid data in block map file: size " << size << ", blksize " << blksize
               << ", range_count " << range_count << ", lines " << lines.size();
    return {};
  }

  const std::string& block_dev = lines[0];
  android::base::unique_fd fd(TEMP_FAILURE_RETRY(open(block_dev.c_str(), O_RDONLY)));
  if (fd == -1) {
    PLOG(ERROR) << "failed to open block device " << block_dev;
    return {};
  }

  RangeSet ranges;
  size_t remaining_size = blocks * blksize;
  for (size_t i = 0; i < range_count; ++i) {
    const std::string& line = lines[i + 3];
    size_t start, end;
    if (sscanf(line.c_str(), "%zu %zu\n", &start, &end) != 2) {
      LOG(ERROR) << "failed to parse range " << i << ": " << line;
      return {};
    }
    size_t range_size = (end - start) * blksize;
    if (end <= start || (end - start) > SIZE_MAX / blksize || range_size > remaining_size) {
      LOG(ERROR) << "Invalid range: " << start << " " << end;
      return {};
    }
    ranges.PushBack({ start, end });
  }

  return std::make_unique<BlockMapDataReader>(fd.release(), blksize, size, ranges);
}

std::vector<std::pair<uint64_t, uint64_t>> BlockMapDataReader::ConstructReadRanges(
    uint64_t offset, uint64_t fetch_size) const {
  if (fetch_size > file_size_ || offset > file_size_ - fetch_size) {
    LOG(ERROR) << "Out of bound read, offset: " << offset << ", fetch size: " << fetch_size
               << ", file size: " << file_size_;
    return {};
  }

  std::vector<std::pair<uint64_t, uint64_t>> result;
  uint64_t count = 0;
  for (const auto& [range_start, range_end] : ranges_) {
    uint64_t range_size = (range_end - range_start) * block_size_;
    if (count + range_size <= offset) {
      count += range_size;
      continue;
    }

    uint64_t start = range_start * block_size_;
    if (count < offset) {
      start += offset - count;
    }

    uint64_t end = range_end * block_size_;
    if (count + range_size >= offset + fetch_size) {
      end -= (count + range_size) - (offset + fetch_size);
      result.emplace_back(start, end);

      return result;
    }

    result.emplace_back(start, end);
    count += range_size;
  }

  return {};
}

int BlockMapDataReader::Read(uint32_t start_block, uint8_t* buffer, uint32_t fetch_size) const {
  uint64_t offset = static_cast<uint64_t>(start_block) * block_size_;
  return ReadFromOffset(offset, buffer, fetch_size) ? 0 : -EIO;
}

bool BlockMapDataReader::ReadFromOffset(uint64_t offset, uint8_t* buffer,
                                        uint64_t fetch_size) const {
  auto read_ranges = ConstructReadRanges(offset, fetch_size);
  if (read_ranges.empty()) {
    return false;
  }

  uint8_t* next_out = buffer;
  for (const auto& [start, end] : read_ranges) {
    if (TEMP_FAILURE_RETRY(lseek64(fd_, start, SEEK_SET)) == -1) {
      fprintf(stderr, "Failed to seek to %" PRIu64 ": %s\n", start, strerror(errno));
      return false;
    }

    if (!android::base::ReadFully(fd_, next_out, end - start)) {
      fprintf(stderr, "Failed to read %" PRIu64 " bytes: %s\n", end - start, strerror(errno));
      return false;
    }

    next_out += end - start;
  }
  return true;
}

std::unique_ptr<FuseDataReaderBase> CreateFuseDataReader(const std::string& package_path) {
  if (package_path.empty()) {
    return nullptr;
  }

  if (package_path[0] != '@') {
    return std::make_unique<FileDataReader>(package_path, 65536);
  }

  return BlockMapDataReader::ParseBlockMap(package_path.substr(1));
}

bool start_installation_fuse(const std::string& path, const std::string& mount_point) {
  std::unique_ptr<FuseDataReaderBase> fuse_data = CreateFuseDataReader(path);
  if (fuse_data == nullptr || !*fuse_data) {
    return false;
  }

  provider_vtab vtab;
  vtab.read_block = std::bind(&FuseDataReaderBase::Read, fuse_data.get(), std::placeholders::_1,
                              std::placeholders::_2, std::placeholders::_3);
  vtab.close = [&fuse_data]() { close(fuse_data->fd()); };

  if (android::base::StartsWith(path, "/sdcard")) {
    // The installation process expects to find the sdcard unmounted. Unmount it with MNT_DETACH so
    // that our open file continues to work but new references see it as unmounted.
    umount2("/sdcard", MNT_DETACH);
  }

  return run_fuse_sideload(vtab, fuse_data->file_size(), fuse_data->block_size(),
                           mount_point.c_str()) == 0;
}

int StartFuseAndInstallPackage(
    const std::string& file_path, const std::string& mount_point, int time_out,
    const std::function<bool(const std::string&, const std::string&)>& fuse_starter,
    const std::function<int(const std::string&)>& install_function) {
  // We used to use fuse in a thread as opposed to a process. Since accessing
  // through fuse involves going from kernel to userspace to kernel, it leads
  // to deadlock when a page fault occurs. (Bug: 26313124)
  pid_t child;
  if ((child = fork()) == 0) {
    bool status = fuse_starter(file_path, mount_point);

    _exit(status ? EXIT_SUCCESS : EXIT_FAILURE);
  }

  int status;
  auto tear_down = [child, &status, &mount_point](bool waited) {
    if (!waited) {
      // Calling stat() on this magic filename signals the fuse
      // filesystem to shut down.
      std::string exit_pathname = mount_point + "/" + FUSE_SIDELOAD_HOST_EXIT_FLAG;
      struct stat sb;
      stat(exit_pathname.c_str(), &sb);

      waitpid(child, &status, 0);
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
      LOG(ERROR) << "Error exit from the fuse process: " << WEXITSTATUS(status);
    }
  };

  for (int i = 0; i < time_out; ++i) {
    if (waitpid(child, &status, WNOHANG) == -1) {
      LOG(ERROR) << "Failed to start subprocess";
      tear_down(true);
      return INSTALL_ERROR;
    }

    std::string fuse_pathname = mount_point + "/" + FUSE_SIDELOAD_HOST_FILENAME;
    struct stat sb;
    if (stat(fuse_pathname.c_str(), &sb) != -1) {
      // The mounted path is ready to use.
      break;
    }

    if (errno == ENOENT && i < time_out - 1) {
      sleep(1);
      continue;
    } else {
      PLOG(ERROR) << "Timed out waiting for the fuse-provided package.";
      kill(child, SIGKILL);
      tear_down(false);
      return INSTALL_ERROR;
    }
  }

  int result = install_function(mount_point);
  tear_down(false);

  return result;
}
