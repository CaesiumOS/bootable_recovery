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

#include <map>
#include <string>
#include <vector>

// Parses the non-a/b update metrics |lines|, and adds the result to the |metrics| accordingly.
void parse_non_ab_update_metrics(const std::vector<std::string>& lines,
                                 std::map<std::string, int64_t>* metrics);
// Parses the sideload history and non-a/b update metrics in the last_install file. Returns a map
// with entries as "metrics_name: value". If no such file exists, returns an empty map.
std::map<std::string, int64_t> parse_last_install(const std::string& file_name);
