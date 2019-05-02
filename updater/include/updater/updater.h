/*
 * Copyright (C) 2009 The Android Open Source Project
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

#include <stdio.h>

#include <string>
#include <unordered_map>
#include <vector>

#include <ziparchive/zip_archive.h>

#include "applypatch/applypatch.h"

class UpdaterInfo {
 public:
  virtual ~UpdaterInfo() = default;

  // On device, it's a simple wrapper around android::base::GetProperty
  // For host simulation, it looks for the value of system property |key| in the preprocessed
  // build.prop.
  virtual std::string GetProperty(const std::string& key, const std::string& default_value) const;

  // On device, it's a no-op.
  // For host simulation, it looks up the corresponding temp file name for the block device. If
  // found, update the |dev_name|. Return true if the temp file exists, and false otherwise.
  virtual std::string FindBlockDeviceName(const std::string& dev_name) const {
    return dev_name;
  }

  virtual bool UpdateBlockDeviceNameForPartition(Partition* /* partition */) const {
    return true;
  }

  FILE* cmd_pipe;
  ZipArchiveHandle package_zip;
  int version;

  uint8_t* package_zip_addr;
  size_t package_zip_len;
};

class MockBlockDevice;

class SimulatorUpdaterInfo : public UpdaterInfo {
 public:
  SimulatorUpdaterInfo(std::unordered_map<std::string, MockBlockDevice> blockdev_name_map,
                       std::unordered_map<std::string, std::string> prop_map_);

  std::string GetProperty(const std::string& key, const std::string& default_value) const override;

  std::string FindBlockDeviceName(const std::string& name) const override;

  bool UpdateBlockDeviceNameForPartition(Partition* partition) const override;

 private:
  // Map from the blockdev name to the mocked block device, host simulation only.
  std::unordered_map<std::string, MockBlockDevice> blockdev_name_map_;
  // Map to store the system props, host simulation only.
  std::unordered_map<std::string, std::string> prop_map_;
};
