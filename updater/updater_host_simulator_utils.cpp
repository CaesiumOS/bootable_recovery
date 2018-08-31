/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "updater/updater_utils.h"

#include <unordered_map>

#include <android-base/logging.h>
#include <android-base/strings.h>

#include "updater/mock_block_device.h"
#include "updater/updater.h"

bool UpdaterInfo::FindMockBlockDevice(const std::string& block_device,
                                      std::string* mounted_file_path) {
  CHECK(mounted_file_path != nullptr);
  if (blockdev_name_map.find(block_device) == blockdev_name_map.end()) {
    return false;
  }

  *mounted_file_path = blockdev_name_map.at(block_device).mounted_file_path;
  blockdev_name_map.at(block_device).updated = true;
  return true;
}

std::string get_property(State* state, const std::string& key, const std::string& default_value) {
  UpdaterInfo* ui = static_cast<UpdaterInfo*>(state->cookie);
  if (ui->prop_map.find(key) == ui->prop_map.end()) {
    LOG(WARNING) << "Failed to find property: " << key;
    return default_value;
  }

  return ui->prop_map[key];
}

Value* HostPlaceHolderFn(const char* name, State* state,
                         const std::vector<std::unique_ptr<Expr>>& /* argv */) {
  std::string warning_message =
      "Skip executing function " + std::string(name) + " in host verification mode";
  LOG(WARNING) << warning_message;
  state->errmsg += (warning_message + "\n");
  return StringValue("t");
}

bool update_blockdev_name(State* state, const std::string& func_name, std::string* dev_name) {
  UpdaterInfo* ui = static_cast<UpdaterInfo*>(state->cookie);
  CHECK(ui != nullptr);
  CHECK(dev_name != nullptr);

  std::string old_name = *dev_name;
  if (!ui->FindMockBlockDevice(old_name, dev_name)) {
    std::string warning_message =
        "Failed to find blockdev: " + old_name + "\n Skipped " + func_name;
    LOG(WARNING) << warning_message;
    state->errmsg += (warning_message + "\n");
    return false;
  }

  return true;
}

bool update_patch_partition_blockdev_name(State* state, const std::string& func_name,
                                          Partition* filename) {
  return update_blockdev_name(state, func_name, &filename->name);
}
