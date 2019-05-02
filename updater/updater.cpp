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

#include "updater/updater.h"

#include <android-base/logging.h>
#include <android-base/properties.h>

#include "updater/mock_block_device.h"

std::string UpdaterInfo::GetProperty(const std::string& key,
                                     const std::string& default_value) const {
  return android::base::GetProperty(key, default_value);
}

SimulatorUpdaterInfo::SimulatorUpdaterInfo(
    std::unordered_map<std::string, MockBlockDevice> blockdev_name_map,
    std::unordered_map<std::string, std::string> prop_map)
    : blockdev_name_map_(std::move(blockdev_name_map)), prop_map_(std::move(prop_map)) {}

std::string SimulatorUpdaterInfo::GetProperty(const std::string& key,
                                              const std::string& default_value) const {
  if (prop_map_.find(key) == prop_map_.end()) {
    LOG(WARNING) << "Failed to find property: " << key;
    return default_value;
  }

  return prop_map_.at(key);
}

std::string SimulatorUpdaterInfo::FindBlockDeviceName(const std::string& name) const {
  if (blockdev_name_map_.find(name) == blockdev_name_map_.end()) {
    LOG(WARNING) << "Failed to find blockdev: " + name;
    return "";
  }

  return blockdev_name_map_.at(name).mounted_file_path;
}

bool SimulatorUpdaterInfo::UpdateBlockDeviceNameForPartition(Partition* partition) const {
  CHECK(partition);
  std::string name = FindBlockDeviceName(partition->name);
  if (name.empty()) {
    return false;
  }

  partition->name = std::move(name);
  return true;
}
