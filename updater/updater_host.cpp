/*
 * Copyright (C) 2009 The Android Open Source Project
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

#include "updater/updater.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <list>
#include <string>
#include <vector>

#include <android-base/logging.h>
#include <android-base/test_utils.h>
#include <ziparchive/zip_archive.h>

#include "applypatch/applypatch.h"
#include "edify/expr.h"
#include "otautil/SysUtil.h"
#include "updater/blockimg.h"
#include "updater/install.h"
#include "updater/updater_host_utils.h"

// Where in the package we expect to find the edify script to execute.
// (Note it's "updateR-script", not the older "update-script".)
// static constexpr const char* SCRIPT_NAME = "META-INF/com/google/android/updater-script";

static constexpr const char* SCRIPT_NAME = "META-INF/com/google/android/updater-script";

const std::string work_dir = "/usr/local/google/home/xunchang/1/tmp";

static void UpdaterLogger(android::base::LogId /* id */, android::base::LogSeverity /* severity */,
                          const char* /* tag */, const char* /* file */, unsigned int /* line */,
                          const char* message) {
  fprintf(stdout, "%s\n", message);
}

int main(int argc, char** argv) {
  // We don't have logcat yet under recovery. Update logs will always be written to stdout
  // (which is redirected to recovery.log).
  android::base::InitLogging(argv, &UpdaterLogger);

  if (argc != 3 && argc != 4) {
    LOG(ERROR) << "unexpected number of arguments: " << argc;
    return 1;
  }

  std::string source_target_file = argv[1];
  std::string package_filename = argv[2];

  std::unordered_map<std::string, std::string> build_prop;
  std::unordered_map<std::string, std::string> file_map;
  std::list<TemporaryFile> temp_files;

  ZipArchiveHandle src_tf_handle;
  int ret = OpenArchive(source_target_file.c_str(), &src_tf_handle);
  if (ret != 0) {
    LOG(ERROR) << "failed to open source target file " << source_target_file << ": "
               << ErrorCodeString(ret);
    CloseArchive(src_tf_handle);
    return 1;
  }
  if (!set_up_source_target_files(src_tf_handle, work_dir, &build_prop, &file_map, &temp_files)) {
    LOG(ERROR) << "Failed to prepare the source target file: " << source_target_file
               << " for ota update verification";
    CloseArchive(src_tf_handle);
    return 1;
  }

  CloseArchive(src_tf_handle);

  MemMapping map;
  if (!map.MapFile(package_filename)) {
    LOG(ERROR) << "failed to map package " << argv[3];
    return 1;
  }
  ZipArchiveHandle ota_package_handle;
  int open_err =
      OpenArchiveFromMemory(map.addr, map.length, package_filename.c_str(), &ota_package_handle);
  if (open_err != 0) {
    LOG(ERROR) << "failed to open package " << package_filename << ": "
               << ErrorCodeString(open_err);
    CloseArchive(ota_package_handle);
    return 1;
  }

  // Extract the script from the package.
  std::string script;
  if (!read_entry_to_string(ota_package_handle, SCRIPT_NAME, &script)) {
    LOG(ERROR) << "Failed to load updater script in " << package_filename;
    CloseArchive(ota_package_handle);
    return 1;
  }

  // Configure edify's functions.

  RegisterBuiltins();
  RegisterInstallFunctions();
  RegisterBlockImageFunctions();

  // Parse the script.

  std::unique_ptr<Expr> root;
  int error_count = 0;
  int error = parse_string(script.c_str(), &root, &error_count);
  if (error != 0 || error_count > 0) {
    LOG(ERROR) << error_count << " parse errors";
    CloseArchive(ota_package_handle);
    return 6;
  }

  TemporaryFile src_back_up(work_dir);
  cache_temp_source = src_back_up.path;

  // Evaluate the parsed script.
  UpdaterInfo updater_info;
  updater_info.cmd_pipe = stderr;
  updater_info.package_zip = ota_package_handle;
  updater_info.version = 3;
  updater_info.package_zip_addr = map.addr;
  updater_info.package_zip_len = map.length;
  updater_info.blockdev_name_map = std::move(file_map);
  updater_info.prop_map = std::move(build_prop);

  State state(script, &updater_info);

  LOG(INFO) << "\nStart updater simulation of " << package_filename << std::endl;
  std::string result;
  bool status = Evaluate(&state, root, &result);

  if (!status) {
    if (state.errmsg.empty()) {
      LOG(ERROR) << "script aborted (no error message)";
    } else {
      LOG(ERROR) << "script aborted: " << state.errmsg;
    }
    LOG(ERROR) << "Failed to verify package " << package_filename;
    if (updater_info.package_zip) {
      CloseArchive(updater_info.package_zip);
    }
    return 7;
  }

  LOG(INFO) << "script succeeded, result: " << result << std::endl
            << "Successfully verified package " << package_filename;

  if (updater_info.package_zip) {
    CloseArchive(updater_info.package_zip);
  }

  return 0;
}
