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

#include "updater/updater_host_simulator_utils.h"

#include <unordered_map>

#include <android-base/logging.h>

#include "updater/updater.h"

bool UpdaterInfo::FindMockedBlockDevice(const std::string& block_device,
                                        std::string* mounted_file_path) {
  CHECK(mounted_file_path != nullptr);
  if (blockdev_name_map.find(block_device) == blockdev_name_map.end()) {
    return false;
  }

  *mounted_file_path = blockdev_name_map.at(block_device).mounted_file_path;
  blockdev_name_map.at(block_device).updated = true;
  return true;
}

Value* HostPlaceHolderFn(const char* name, State* state,
                         const std::vector<std::unique_ptr<Expr>>& /* argv */) {
  std::string warning_message =
      "Skip executing function " + std::string(name) + " in host verification mode";
  LOG(WARNING) << warning_message;
  state->errmsg += (warning_message + "\n");
  return StringValue("t");
}

bool blockdev_name_lookup(State* state, const std::string& dev_name, const std::string& func_name,
                          std::string* tempfile_name) {
  UpdaterInfo* ui = static_cast<UpdaterInfo*>(state->cookie);
  CHECK(ui != nullptr);
  CHECK(tempfile_name != nullptr);

  if (!ui->FindMockedBlockDevice(dev_name, tempfile_name)) {
    std::string warning_message =
        "Failed to find blockdev: " + dev_name + "\n Skipped " + func_name;
    LOG(WARNING) << warning_message;
    state->errmsg += (warning_message + "\n");
    return false;
  }

  return true;
}
