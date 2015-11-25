/*
 * Copyright (C) 2015 The Android Open Source Project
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

#ifndef _RECOVERY_BOOTLOADER_BASE_H
#define _RECOVERY_BOOTLOADER_BASE_H

#include <string.h>

#include "bootloader.h"

/*
 * Device may define its own bootloader_message struct and manipulating
 * functions in device/<vendor>/<device>/recovery/. For example, the
 * reserved field in bootloader_message struct can be customized to store
 * device-specific data.
 *
 *   struct device_specific_bootloader_message {
 *     char command[32];
 *     char status[32];
 *     char recovery[768];
 *     char stage[32];
 *     char slot_suffix[32];
 *     char new_field[32];
 *     char new_reserved[160];
 *   };
 *
 * It's strongly recommended to assert the compatibility of the custom struct.
 * For example, one way is to add compile time assertions in device-specific
 * bootloader lib implementation.
 *
 *   static_assert(offsetof(bootloader_message, reserved) == 896,
 *       "reserved offset has changed");
 *   static_assert(sizeof(bootloader_message) == 1088,
 *       "struct size has changed");
 */
class Bootloader {
  public:
    Bootloader() = default;
    virtual ~Bootloader() = default;

    /* Read and write the bootloader command from the "misc" partition.
     * These return zero on success.
     */
    virtual int get_bootloader_message(bootloader_message* out) { return -1; };
    virtual int set_bootloader_message(const bootloader_message* in) { return -1; };

    virtual int clear_bootloader_message() {
        bootloader_message boot;
        memset(&boot, 0, sizeof(boot));
        return set_bootloader_message(&boot);
    };

    virtual int set_sdcard_update_bootloader_message() {
        bootloader_message boot;
        memset(&boot, 0, sizeof(boot));
        strlcpy(boot.command, "boot-recovery", sizeof(boot.command));
        strlcpy(boot.recovery, "recovery\n", sizeof(boot.recovery));
        return set_bootloader_message(&boot);
    }
};

// The device-specific library must define this function to instantiate their
// derived Bootloader class.
Bootloader* make_bootloader();

#endif  // _RECOVERY_BOOTLOADER_BASE_H
