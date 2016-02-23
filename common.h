/*
 * Copyright (C) 2007 The Android Open Source Project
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

#ifndef RECOVERY_COMMON_H
#define RECOVERY_COMMON_H

#include <stdio.h>
#include <stdarg.h>

#include "device.h"

#define LOGE(...) ui_print("E:" __VA_ARGS__)
#define LOGW(...) fprintf(stdout, "W:" __VA_ARGS__)
#define LOGI(...) fprintf(stdout, "I:" __VA_ARGS__)

#if 0
#define LOGV(...) fprintf(stdout, "V:" __VA_ARGS__)
#define LOGD(...) fprintf(stdout, "D:" __VA_ARGS__)
#else
#define LOGV(...) do {} while (0)
#define LOGD(...) do {} while (0)
#endif

#define STRINGIFY(x) #x
#define EXPAND(x) STRINGIFY(x)

typedef struct fstab_rec Volume;

// Constants with constexpr will default to a static scope.
constexpr const char* COMMAND_FILE = "/cache/recovery/command";
constexpr const char* LAST_INSTALL_FILE = "/cache/recovery/last_install";
constexpr const char* LAST_KMSG_FILE = "/cache/recovery/last_kmsg";
constexpr const char* LAST_LOG_FILE = "/cache/recovery/last_log";
constexpr const char* LOCALE_FILE = "/cache/recovery/last_locale";
constexpr const char* LOG_FILE = "/cache/recovery/log";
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

/* recovery.cpp */
// fopen a file, mounting volumes and making parent dirs as necessary.
FILE* fopen_path(const char* path, const char* mode);

void check_and_fclose(FILE* fp, const char* name);

void ui_print(const char* format, ...);

bool is_battery_ok();

bool is_ro_debuggable();

void copy_logs();

void finish_recovery(const char* send_intent);

bool wipe_cache(bool should_confirm, Device* device);

bool wipe_data(int should_confirm, Device* device);

int get_menu_selection(const char* const* headers, const char* const* items,
        int menu_only, int initial_selection, Device* device);

char* browse_directory(const char* path, Device* device);

extern bool modified_flash;
extern bool has_cache;

#endif  // RECOVERY_COMMON_H
