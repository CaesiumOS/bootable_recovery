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

#ifndef _RECOVERY_PMSG_H__
#define _RECOVERY_PMSG_H__

#include <android/log.h>
#include <log/logger.h>
#include <private/android_logger.h>

ssize_t inline __pmsg_write(const char *filename, const char *buf, size_t len) {
    return pmsg_write(LOG_ID_SYSTEM, ANDROID_LOG_INFO, filename, buf, len);
}

#endif /* _RECOVERY_PMSG_H__ */
