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

#ifndef _UPDATER_UTILS_H_
#define _UPDATER_UTILS_H_

#include <memory>
#include <string>
#include <vector>

#include "applypatch/applypatch.h"
#include "edify/expr.h"

// On device, it's a simple wrapper around android::base::GetProperty
// For host simulation, it looks for the value of system property |key| in the preprocessed
// build.prop.
std::string get_property(State* state, const std::string& key, const std::string& default_value);

// A place holder for unsupported functions in host simulation mode; this avoids unintentional
// aborts when we parse the script, and instead we'll print a warning.
Value* HostPlaceHolderFn(const char* name, State* state,
                         const std::vector<std::unique_ptr<Expr>>& argv);

// On device, it's a no-op.
// For host simulation, it looks up the corresponding temp file name for the block device. If
// found, update the |dev_name|. Return true if the temp file exists, and false otherwise.
bool update_blockdev_name(State* state, const std::string& func_name, std::string* dev_name);

// On device, it's a no-op.
// For host simulation, replace the blockdev_name embedded in the |filename| by the
// corresponding temp file path. Set the |filename| to empty if the temp file doesn't exist. Return
// false if the |filename| has a syntax error, and true otherwise.
bool update_patch_partition_blockdev_name(State* state, const std::string& func_name,
                                          Partition* filename);

#endif  // _UPDATER__UTILS_H_
