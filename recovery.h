/*
 * Copyright (C) 2016 The Android Open Source Project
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

#include <stdio.h>

#include "device.h"

constexpr const char* COMMAND_FILE = "/cache/recovery/command";
constexpr const char* LOCALE_FILE = "/cache/recovery/last_locale";
constexpr const char* LOG_FILE = "/cache/recovery/log";
constexpr const char* LAST_INSTALL_FILE = "/cache/recovery/last_install";
constexpr const char* LAST_KMSG_FILE = "/cache/recovery/last_kmsg";
constexpr const char* LAST_LOG_FILE = "/cache/recovery/last_log";
constexpr const char* TEMPORARY_LOG_FILE = "/tmp/recovery.log";
constexpr const char* TEMPORARY_INSTALL_FILE = "/tmp/last_install";

constexpr const char* CACHE_LOG_DIR = "/cache/recovery";
constexpr const char* INTENT_FILE = "/cache/recovery/intent";

constexpr const char* CACHE_ROOT = "/cache";
constexpr const char* DATA_ROOT = "/data";
constexpr const char* SDCARD_ROOT = "/sdcard";

constexpr int KEEP_LOG_COUNT = 10;
constexpr int MAX_ARG_LENGTH = 4096;
constexpr int MAX_ARGS = 100;

constexpr int BATTERY_READ_TIMEOUT_IN_SEC = 10;
// GmsCore enters recovery mode to install package when having enough battery
// percentage. Normally, the threshold is 40% without charger and 20% with charger.
// So we should check battery with a slightly lower limitation.
constexpr int BATTERY_OK_PERCENTAGE = 20;
constexpr int BATTERY_WITH_CHARGER_OK_PERCENTAGE = 15;

void finish_recovery(const char* send_intent);

bool wipe_cache(bool should_confirm, Device* device);

bool wipe_data(int should_confirm, Device* device);

bool is_battery_ok();

/* Util functions */
int get_menu_selection(const char* const * headers, const char* const * items,
        int menu_only, int initial_selection, Device* device);

char* browse_directory(const char* path, Device* device);

void copy_logs();

void check_and_fclose(FILE* fp, const char* name);
