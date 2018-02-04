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

#include <string>

#include <android-base/logging.h>

#include "otautil/error_code.h"
#include "updater/updater_host_simulator.h"

const std::string work_dir = "/usr/local/google/home/xunchang/1/tmp";

// TODO(xunchang) Implement a logger with verbose options.
static void UpdaterLogger(android::base::LogId /* id */, android::base::LogSeverity /* severity */,
                          const char* /* tag */, const char* /* file */, unsigned int /* line */,
                          const char* message) {
  fprintf(stdout, "%s\n", message);
}

int main(int argc, char** argv) {
  // We don't have logcat yet under recovery. Update logs will always be written to stdout
  // (which is redirected to recovery.log).
  android::base::InitLogging(argv, &UpdaterLogger);

  // TODO(xunchang) Compare the updated images with the target image.
  if (argc != 3 && argc != 4) {
    LOG(ERROR) << "unexpected number of arguments: " << argc;
    return 1;
  }

  std::string source_target_file = argv[1];
  std::string package_filename = argv[2];

  ErrorCode error_code = ErrorCode::kNoError;
  CauseCode cause_code = CauseCode::kNoCause;
  if (!simulate_update(source_target_file, package_filename, work_dir, &error_code, &cause_code)) {
    return 1;
  }

  return 0;
}
