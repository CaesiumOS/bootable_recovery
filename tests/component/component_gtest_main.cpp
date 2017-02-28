/*
 * Copyright (C) 2017 The Android Open Source Project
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
#include <string.h>
#include <string>

#include <android-base/properties.h>
#include <fs_mgr.h>
#include <gtest/gtest.h>
#include "android-base/strings.h"

static bool parse_misc() {
  // The fstab path is "/fstab.${ro.hardware}".
  std::string ro_hardware = android::base::GetProperty("ro.hardware", "");
  if (ro_hardware.empty()) {
    printf("failed to get ro.hardware\n");
    return false;
  }

  std::string fstab_path = "/fstab." + ro_hardware;
  fstab* fstab = fs_mgr_read_fstab(fstab_path.c_str());
  if (fstab == nullptr) {
    printf("failed to read %s\n", fstab_path.c_str());
    return false;
  }

  fstab_rec* record = fs_mgr_get_entry_for_mount_point(fstab, "/misc");
  return (record != nullptr);
}

int main(int argc, char** argv) {
  if (parse_misc()) {
    ::testing::InitGoogleTest(&argc, argv);
  } else {
    char** gtest_argv = static_cast<char**>(calloc(argc + 1, sizeof(char*)));
    if (gtest_argv == nullptr) {
      printf("failed to allocate %d bytes\n", argc + 1);
      return -1;
    }

    bool has_filter = false;
    for (int i = 0; i < argc; i++) {
      gtest_argv[i] = argv[i];
      // If the arguments already contains the gtest_filter parameter, the caller will
      // control which tests to run.
      if (android::base::StartsWith(argv[i], "--gtest_filter")) {
        has_filter = true;
      }
    }
    // Do not run the UncryptTest and BootloaderMessageTest if the device doesn't have
    // a /misc partition.
    char extra_filter[] = "--gtest_filter=-UncryptTest*:BootloaderMessageTest*";
    if (!has_filter) {
      gtest_argv[argc] = extra_filter;
      argc++;
    }

    ::testing::InitGoogleTest(&argc, gtest_argv);
    free(gtest_argv);
  }

  int result = RUN_ALL_TESTS();
  return result;
}
