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

#include <stdio.h>

#include "minui/minui.h"

// Try to load the image on host that contains the recovery font in checkbuild.
// Arguments:
//   path to the png file, e.g. $(TARGET_RECOVERY_ROOT_OUT)/res/images/font.png
// Returns:
//   0 on success, and 1 otherwise.

int main(int argc, char** argv) {
  if (argc != 2) {
    printf("%s: Expected 2 arguments, got %d\n", __FILE__, argc);
    return 1;
  }

  GRFont* gr_font = nullptr;
  int ret = gr_init_font(argv[1], &gr_font);
  if (ret != 0) {
    printf("Failed to init font: %d\n", ret);
    return 1;
  }

  free(gr_font);

  return 0;
}
