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

#include <memory>
#include <string>
#include <vector>

#include "edify/expr.h"

struct State;

void RegisterInstallFunctions();

// uiPrintf function prints msg to screen as well as logs
void uiPrintf(State* _Nonnull state, const char* _Nonnull format, ...)
    __attribute__((__format__(printf, 2, 3)));

// A place holder for unsupported functions in host simulation mode; this avoids unintentional
// aborts when we parse the script, and instead we'll print a warning.
Value* _Nonnull HostPlaceHolderFn(const char* _Nonnull name, State* _Nonnull state,
                                  const std::vector<std::unique_ptr<Expr>>& argv);
