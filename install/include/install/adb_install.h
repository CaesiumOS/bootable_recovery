/*
 * Copyright (C) 2012 The Android Open Source Project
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

#include <recovery_ui/ui.h>

// Applies a package via `adb sideload` or `adb rescue`. Returns the install result (in `enum
// InstallResult`). A non-null reboot_target is required if rescue_mode is true, which will contain
// the target to boot into upon a successful finish.
int ApplyFromAdb(RecoveryUI* ui, bool rescue_mode, std::string* reboot_target = nullptr);
