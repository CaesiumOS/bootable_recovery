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

#ifndef _UPDATER_INSTALL_H_
#define _UPDATER_INSTALL_H_

#include <string>

struct State;

void RegisterInstallFunctions();

// uiPrintf function prints msg to screen as well as logs
void uiPrintf(State* _Nonnull state, const char* _Nonnull format, ...)
    __attribute__((__format__(printf, 2, 3)));

#ifndef __ANDROID__
// Look up the corresponding temp file name for the block device. If found, put the result in
// |tempfile_name|. Return true if the temp file exists, and false otherwise.
bool blockdev_name_lookup(State* _Nonnull state, const std::string& dev_name,
                          const std::string& func_name, std::string* _Nonnull tempfile_name);
#endif  // __ANDROID__

#endif
