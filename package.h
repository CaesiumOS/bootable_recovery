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

#pragma once

#include <stdint.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <ziparchive/zip_archive.h>

#include "otautil/sysutil.h"
#include "package_interface.h"

// This class wraps the package in memory, i.e. a memory mapped package, or a package loaded
// to a string/vector.
class PackageFromMemory : public PackageInterface {
 public:
  // Constructs the class from a file. We will memory maps the file later.
  PackageFromMemory(const std::string& path, std::function<void(float)> set_progress)
      : addr_(nullptr),
        package_size_(0),
        path_(path),
        zip_handle_(nullptr),
        set_progress_(std::move(set_progress)) {}

  // Constructs the class from the package bytes in |content|.
  PackageFromMemory(std::vector<uint8_t> content, std::function<void(float)> set_progress);

  ~PackageFromMemory() override;

  // Memory maps the package file if necessary. Initializes the start address and size of the
  // package.
  bool Init() override;

  uint64_t GetPackageSize() override {
    return package_size_;
  }

  bool ReadFromOffset(uint8_t* data, uint64_t byte_count, uint64_t offset) override;

  bool CalculateHashFromOffset(std::map<std::string, std::vector<uint8_t>>* digest_map,
                               uint64_t length, uint64_t start) override;

  void SetProgress(float progress) override;

  ZipArchiveHandle GetZipArchiveHandle() override;

 private:
  const uint8_t* addr_;    // Start address of the package in memory.
  uint64_t package_size_;  // Package size in bytes.

  // The memory mapped package.
  MemMapping map_;
  // A copy of the package content, valid only if we create the class with the exact bytes of
  // the package.
  std::vector<uint8_t> package_content_;
  // The physical path to the package, "unknown" if we create the class with the package content.
  std::string path_;

  // The ZipArchiveHandle of the package.
  ZipArchiveHandle zip_handle_;
  // An optional function to update the progress.
  std::function<void(float)> set_progress_;
  // The buffer to log error messages.
  std::vector<std::string> log_buffer_;
};

// TODO(xunchang) Implement the PackageFromFd.
