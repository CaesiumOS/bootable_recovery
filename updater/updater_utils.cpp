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

#include <android-base/properties.h>

std::string get_property(State* /* state */, const std::string& key,
                         const std::string& default_value) {
  return android::base::GetProperty(key, default_value);
}

bool update_blockdev_name(State* /* state */, const std::string& /* func_name */,
                          std::string* /* dev_name */) {
  return true;
}

bool update_applypatch_blockdev_name(State* /* state */, const std::string& /* func_name */,
                                     bool /* is_target */, std::string* /* filename */) {
  return true;
}
