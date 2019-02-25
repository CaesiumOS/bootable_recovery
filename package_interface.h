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

// This class serves as a wrapper for an OTA update package. It aims to provide the common
// interface for both packages loaded in memory and packages read from fd.
class PackageInterface {
 public:
  virtual ~PackageInterface() = default;

  virtual bool Init() = 0;

  // Returns the package size in bytes.
  virtual uint64_t GetPackageSize() = 0;

  // Reads |byte_count| data starting from |offset|, and puts the result in |data|.
  virtual bool ReadFromOffset(uint8_t* data, uint64_t byte_count, uint64_t offset) = 0;

  // Calculates the hash for |length| bytes data starting from |start|. The types of digest
  // needed (e.g. "sha1", "sha256") are provided in |digest_map|. And this function updates
  // the digest_map with the computed result.
  virtual bool CalculateHashFromOffset(std::map<std::string, std::vector<uint8_t>>* digest_map,
                                       uint64_t length, uint64_t start) = 0;

  // Opens the package as a zip file and returns the ZipArchiveHandle.
  virtual ZipArchiveHandle GetZipArchiveHandle() = 0;

  // Updates the progress in fraction during package verification.
  virtual void SetProgress(float progress) = 0;
};
