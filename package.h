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

class PackageFromMemory : public PackageInterface {
 public:
  PackageFromMemory(const std::string& path, std::function<void(float)> set_progress)
      : addr_(nullptr), package_size_(0), path_(path), set_progress_(std::move(set_progress)) {}

  PackageFromMemory(std::vector<uint8_t> content, std::function<void(float)> set_progress);

  ~PackageFromMemory() override;

  bool Init() override;

  uint64_t GetPackageSize() override {
    return package_size_;
  }

  bool ReadFromOffset(uint8_t* data, uint64_t byte_count, uint64_t offset) override;

  bool RangeSha(uint64_t start, uint64_t length,
                std::map<std::string, std::vector<uint8_t>>* digest_map) override;

  void SetProgress(float progress) override;

  ZipArchiveHandle GetZipArchiveHandle() override;

 private:
  const uint8_t* addr_;
  uint64_t package_size_;

  MemMapping map_;
  std::vector<uint8_t> package_content_;
  std::string path_;
  ZipArchiveHandle zip_handle_;

  std::function<void(float)> set_progress_;
  std::vector<std::string> log_buffer_;
};