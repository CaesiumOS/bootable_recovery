/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include <hardware/boot_control.h>
#include <hardware/hardware.h>

// Methods of the reference implementation of the boot control HAL.

void BootControl_init(boot_control_module_t* module);
unsigned int BootControl_getNumberSlots(boot_control_module_t* module);
unsigned int BootControl_getCurrentSlot(boot_control_module_t* module);
int BootControl_markBootSuccessful(boot_control_module_t* module);
int BootControl_setActiveBootSlot(boot_control_module_t* module, unsigned int slot);
int BootControl_setSlotAsUnbootable(struct boot_control_module* module, unsigned int slot);
int BootControl_isSlotBootable(struct boot_control_module* module, unsigned int slot);
int BootControl_isSlotMarkedSuccessful(struct boot_control_module* module, unsigned int slot);
const char* BootControl_getSuffix(boot_control_module_t* module, unsigned int slot);

boot_control_module_t* BootControl_New();
void BootControl_Delete(boot_control_module_t*);
