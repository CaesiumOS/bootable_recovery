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

#ifndef _UPDATER_UPDATER_HOST_SIMULATOR_UTILS_H_
#define _UPDATER_UPDATER_HOST_SIMULATOR_UTILS_H_

#include <vector>

#include "edify/expr.h"

// A place holder for unsupported functions in host simulation mode; this avoids unintentional
// aborts when we parse the script, and instead we'll print a warning.
Value* HostPlaceHolderFn(const char* name, State* state,
                         const std::vector<std::unique_ptr<Expr>>& argv);

// Look up the corresponding temp file name for the block device. If found, put the result in
// |tempfile_name|. Return true if the temp file exists, and false otherwise.
bool blockdev_name_lookup(State* state, const std::string& dev_name, const std::string& func_name,
                          std::string* tempfile_name);

#endif  // _UPDATER_UPDATER_HOST_SIMULATOR_UTILS_H_
