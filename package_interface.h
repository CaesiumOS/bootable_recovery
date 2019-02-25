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

#include <map>
#include <string>
#include <vector>

#include <ziparchive/zip_archive.h>

class PackageInterface {
 public:
  virtual ~PackageInterface() = default;

  virtual bool Init() = 0;

  virtual uint64_t GetPackageSize() = 0;

  virtual bool ReadFromOffset(uint8_t* data, uint64_t byte_count, uint64_t offset) = 0;

  virtual bool RangeSha(uint64_t start, uint64_t length,
                        std::map<std::string, std::vector<uint8_t>>* digest_map) = 0;

  virtual ZipArchiveHandle GetZipArchiveHandle() = 0;

  virtual void SetProgress(float progress) = 0;
};
