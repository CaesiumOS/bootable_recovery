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

#pragma once

#include <string>
#include <vector>

#include <fs_mgr_overlayfs.h>

#include "recovery_ui/device.h"

/*
 * Class AutoMountMetadata is ported from system/core/fastboot/device/utility.h.
 * The possible improvement is to create a common code for this class in the future.
 */
class AutoMountMetadata {
public:
  AutoMountMetadata();
  ~AutoMountMetadata();
  explicit operator bool() const { return mounted_; }

private:
  android::fs_mgr::Fstab fstab_;
  bool mounted_ = false;
  bool should_unmount_ = false;
};

Device::BuiltinAction start_recovery(Device* device, const std::vector<std::string>& args);
