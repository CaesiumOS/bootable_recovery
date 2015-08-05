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

#ifndef RECOVERY_SHORT_SHA1_H
#define RECOVERY_SHORT_SHA1_H

#include <stdint.h>
#include <string>

#include "mincrypt/sha.h"

static std::string short_sha1(const uint8_t sha1[SHA_DIGEST_SIZE]) {
    const char* hex = "0123456789abcdef";
    std::string result = "";
    for (size_t i = 0; i < 4; ++i) {
        result.push_back(hex[(sha1[i]>>4) & 0xf]);
        result.push_back(hex[sha1[i] & 0xf]);
    }
    return result;
}

#endif  // RECOVERY_SHORT_SHA1_H
