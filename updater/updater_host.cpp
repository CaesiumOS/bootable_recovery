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
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <ziparchive/zip_archive.h>

#include <applypatch/applypatch.h>
#include "edify/expr.h"
#include "otafault/config.h"
#include "otautil/DirUtil.h"
#include "otautil/SysUtil.h"
#include "otautil/error_code.h"
#include "updater/blockimg.h"
#include "updater/install.h"

#include <android-base/file.h>
#include <android-base/test_utils.h>
#include <android-base/unique_fd.h>
#include <sparse/sparse.h>

// Where in the package we expect to find the edify script to execute.
// (Note it's "updateR-script", not the older "update-script".)
// static constexpr const char* SCRIPT_NAME = "META-INF/com/google/android/updater-script";

using std::string;

const string work_dir = "/usr/local/google/home/xunchang/1/tmp";

static void UpdaterLogger(android::base::LogId /* id */, android::base::LogSeverity /* severity */,
                          const char* /* tag */, const char* /* file */, unsigned int /* line */,
                          const char* message) {
  fprintf(stdout, "%s\n", message);
}

static bool simg_to_img(const string& simg_path, const string& img_path) {
  android::base::unique_fd input(open(simg_path.c_str(), O_RDONLY));
  if (input == -1) {
    PLOG(ERROR) << "Failed to open sparse image path " << simg_path;
    return false;
  }

  android::base::unique_fd output(open(img_path.c_str(), O_WRONLY | O_TRUNC | O_BINARY));
  if (output == -1) {
    PLOG(ERROR) << "Failed to open output image path " << img_path;
    return false;
  }

  std::unique_ptr<sparse_file, decltype(&sparse_file_destroy)> s_file(
      sparse_file_import(input, true, false), sparse_file_destroy);
  if (!s_file) {
    LOG(ERROR) << "Failed to import";
    return false;
  }

  if (sparse_file_write(s_file.get(), output, false, false, false) < 0) {
    LOG(ERROR) << "Failed to write";
    return false;
  }

  return true;
}

static bool parse_build_prop(string prop_path, std::unordered_map<string, string>* props) {
  string prop_content;
  if (!android::base::ReadFileToString(prop_path, &prop_content)) {
    LOG(ERROR) << "Failed to read system build prop from " << prop_path;
    return false;
  }

  std::vector<string> lines = android::base::Split(prop_content, "\n");
  for (const auto& line : lines) {
    if (line.empty() || line[0] == '#') continue;
    if (line.find('=') == string::npos) continue;

    std::vector<string> tokens = android::base::Split(line, "=");
    if (tokens.size() != 2) {
      LOG(WARNING) << "Unexpected build property format in " << line;
      continue;
    }

    string key = android::base::Trim(tokens[0]);
    string value = android::base::Trim(tokens[1]);
    LOG(INFO) << "Adding build property " << key << ": " << value;
    props->emplace(key, value);
  }

  return true;
}

static bool parse_fstab(std::list<TemporaryFile>* temp_files,
                        std::unordered_map<string, string>* file_map) {
  std::unordered_map<string, string> fstab = {
    { "/dev/block/platform/soc.0/f9824900.sdhci/by-name/system", "/system" },
    { "/dev/block/platform/soc.0/f9824900.sdhci/by-name/vendor", "/vendor" },
    { "/dev/block/platform/soc.0/f9824900.sdhci/by-name/boot", "/boot" }
  };

  for (const auto& info : fstab) {
    temp_files->emplace_back(work_dir);

    if (!android::base::StartsWith(info.second, "/")) {
      LOG(ERROR) << "Path " << info.second << " does not start with '/'";
    }

    string temp_file_path = temp_files->back().path;
    string image_path = android::base::StringPrintf("%s/IMAGES/%s.img", work_dir.c_str(),
                                                    info.second.substr(1).c_str());
    if (info.second == "/boot") {
      string partition_content;
      if (!android::base::ReadFileToString(image_path, &partition_content)) {
        LOG(ERROR) << "Failed to read " << image_path;
      }
      LOG(INFO) << "sz: " << partition_content.size();
      if (!android::base::WriteStringToFile(partition_content, temp_file_path)) {
        LOG(ERROR) << "Failed to write " << temp_file_path;
      }
      LOG(ERROR) << "copying " << image_path << " to " << temp_file_path;
      sleep(5);
    } else if (!simg_to_img(image_path, temp_file_path)) {
      LOG(WARNING) << "Failed to convert " << image_path << " to sparse image.";
      continue;
    }

    file_map->emplace(info.first, temp_file_path);
    LOG(INFO) << "mapping " << info.first << " to " << temp_file_path;
  }

  return true;
}

int main(int argc, char** argv) {
  // We don't have logcat yet under recovery. Update logs will always be written to stdout
  // (which is redirected to recovery.log).
  android::base::InitLogging(argv, &UpdaterLogger);

  if (argc != 4 && argc != 5) {
    LOG(ERROR) << "unexpected number of arguments: " << argc;
    // return 1;
  }

  std::string package_filename = argv[1];

  // Extract the script from the package.
  MemMapping map;
  if (!map.MapFile(package_filename)) {
    LOG(ERROR) << "failed to map package " << argv[3];
    return 1;
  }
  ZipArchiveHandle za;
  int open_err = OpenArchiveFromMemory(map.addr, map.length, package_filename.c_str(), &za);
  if (open_err != 0) {
    LOG(ERROR) << "failed to open package " << package_filename << ": "
               << ErrorCodeString(open_err);
    CloseArchive(za);
    return 1;
  }

  std::list<TemporaryFile> temp_files;
  std::unordered_map<string, string> file_map;
  if (!parse_fstab(&temp_files, &file_map)) {
    LOG(ERROR) << "Failed to parse fstab in the package";
    return 1;
  }

  string prop_path = work_dir + "/SYSTEM/build.prop";
  if (access(prop_path.c_str(), R_OK) == -1) {
    PLOG(ERROR) << "Failed to access " << prop_path;
    return 1;
  }
  std::unordered_map<string, string> build_prop;
  if (!parse_build_prop(prop_path, &build_prop)) {
    LOG(ERROR) << "Failed to parse build prop in the package";
    return 1;
  }

#if 0
  ZipString script_name(SCRIPT_NAME);
  ZipEntry script_entry;
  int find_err = FindEntry(za, script_name, &script_entry);
  if (find_err != 0) {
    LOG(ERROR) << "failed to find " << SCRIPT_NAME << " in " << package_filename << ": "
               << ErrorCodeString(find_err);
    CloseArchive(za);
    return 4;
  }

  std::string script;
  script.resize(script_entry.uncompressed_length);
  int extract_err = ExtractToMemory(za, &script_entry, reinterpret_cast<uint8_t*>(&script[0]),
                                    script_entry.uncompressed_length);
  if (extract_err != 0) {
    LOG(ERROR) << "failed to read script from package: " << ErrorCodeString(extract_err);
    CloseArchive(za);
    return 5;
  }
#endif

  std::string script;
  std::string script_path = "/usr/local/google/home/xunchang/1/updater-script";
  android::base::ReadFileToString(script_path, &script);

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
    CloseArchive(za);
    return 6;
  }

  TemporaryFile src_back_up(work_dir);
  cache_temp_source = src_back_up.path;

  // Evaluate the parsed script.
  UpdaterInfo updater_info;
  updater_info.cmd_pipe = stdout;
  updater_info.package_zip = za;
  updater_info.version = 3;
  updater_info.package_zip_addr = map.addr;
  updater_info.package_zip_len = map.length;
  updater_info.blockdev_name_map = std::move(file_map);
  updater_info.prop_map = std::move(build_prop);

  State state(script, &updater_info);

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
