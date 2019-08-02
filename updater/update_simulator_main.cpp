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

#include <getopt.h>
#include <stdlib.h>
#include <unistd.h>

#include <string>
#include <string_view>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/strings.h>

#include "edify/expr.h"
#include "otautil/error_code.h"
#include "otautil/paths.h"
#include "updater/blockimg.h"
#include "updater/build_info.h"
#include "updater/dynamic_partitions.h"
#include "updater/install.h"
#include "updater/simulator_runtime.h"
#include "updater/updater.h"

using namespace std::string_literals;

void Usage(std::string_view name) {
  LOG(INFO) << "Usage: " << name << "[--oem_settings <oem_property_file>]"
            << "[--skip_functions <skip_function_file>]"
            << "[--additional_properties <additional_property_file>"
            << "[--keep_images]"
            << "[--source_images_only]"
            << "[--work_dir <directory_to_extract_files>]"
            << " --source <source_target_file>"
            << " --ota_package <ota_package>";
}

Value* SimulatorPlaceHolderFn(const char* name, State* /* state */,
                              const std::vector<std::unique_ptr<Expr>>& /* argv */,
                              std::string return_value) {
  LOG(INFO) << "Skip function " << name << " in host simulation";
  return StringValue(return_value);
}

int main(int argc, char** argv) {
  // Write the logs to stdout.
  android::base::InitLogging(argv, &android::base::StderrLogger);

  std::string oem_settings;
  std::string skip_function_file;
  std::string source_path;
  std::string package_name;
  std::string work_dir;
  std::string additional_properties;
  bool keep_images = false;
  bool source_images_only = false;

  constexpr struct option OPTIONS[] = {
    { "additional_properties", required_argument, nullptr, 0 },
    { "source_images_only", no_argument, nullptr, 0 },
    { "keep_images", no_argument, nullptr, 0 },
    { "oem_settings", required_argument, nullptr, 0 },
    { "ota_package", required_argument, nullptr, 0 },
    { "skip_functions", required_argument, nullptr, 0 },
    { "source", required_argument, nullptr, 0 },
    { "work_dir", required_argument, nullptr, 0 },
    { nullptr, 0, nullptr, 0 },
  };

  int arg;
  int option_index;
  while ((arg = getopt_long(argc, argv, "", OPTIONS, &option_index)) != -1) {
    if (arg != 0) {
      LOG(ERROR) << "Invalid command argument";
      Usage(argv[0]);
      return EXIT_FAILURE;
    }
    auto option_name = OPTIONS[option_index].name;
    // The same oem property file used during OTA generation. It's needed for file_getprop() to
    // return the correct value for the source build.
    if (option_name == "oem_settings"s) {
      oem_settings = optarg;
    } else if (option_name == "skip_functions"s) {
      skip_function_file = optarg;
    } else if (option_name == "source"s) {
      source_path = optarg;
    } else if (option_name == "ota_package"s) {
      package_name = optarg;
    } else if (option_name == "keep_images"s) {
      keep_images = true;
    } else if (option_name == "work_dir"s) {
      work_dir = optarg;
    } else if (option_name == "additional_properties"s) {
      additional_properties = optarg;
    } else if (option_name == "source_images_only"s) {
      source_images_only = true;
    } else {
      Usage(argv[0]);
      return EXIT_FAILURE;
    }
  }

  if (source_path.empty() || package_name.empty()) {
    Usage(argv[0]);
    return EXIT_FAILURE;
  }

  // Configure edify's functions.
  RegisterBuiltins();
  RegisterInstallFunctions();
  RegisterBlockImageFunctions();
  RegisterDynamicPartitionsFunctions();

  if (!skip_function_file.empty()) {
    std::string content;
    if (!android::base::ReadFileToString(skip_function_file, &content)) {
      PLOG(ERROR) << "Failed to read " << skip_function_file;
      return EXIT_FAILURE;
    }

    auto lines = android::base::Split(content, "\n");
    for (const auto& line : lines) {
      if (line.empty() || android::base::StartsWith(line, "#")) {
        continue;
      }

      auto pieces = android::base::Split(line, " ");
      CHECK(pieces.size() == 1 || pieces.size() == 2) << "Unexpected skip functions in " << line;
      std::string return_value = (pieces.size() == 2) ? pieces[1] : "t";

      RegisterFunction(pieces[0],
                       std::bind(&SimulatorPlaceHolderFn, std::placeholders::_1,
                                 std::placeholders::_2, std::placeholders::_3, return_value));
    }
  }

  TemporaryFile temp_saved_source;
  TemporaryFile temp_last_command;
  TemporaryDir temp_stash_base;

  Paths::Get().set_cache_temp_source(temp_saved_source.path);
  Paths::Get().set_last_command_file(temp_last_command.path);
  Paths::Get().set_stash_directory_base(temp_stash_base.path);

  TemporaryFile cmd_pipe;
  TemporaryDir source_temp_dir;
  if (work_dir.empty()) {
    work_dir = source_temp_dir.path;
  }

  std::unique_ptr<BuildInfo> source_build_info;
  // Treats the input source file as a target-file.
  if (!source_images_only) {
    source_build_info = std::make_unique<BuildInfo>(work_dir, keep_images);
    if (!source_build_info->ParseInputFile(source_path, false)) {
      LOG(ERROR) << "Failed to parse the target file " << source_path;
      return EXIT_FAILURE;
    }
  } else {
    // Treats the input as an extracted image directory.
    source_build_info = std::make_unique<StubBuildInfo>(work_dir, keep_images);
    if (!source_build_info->ParseInputFile(source_path, false)) {
      LOG(ERROR) << "Failed to parse the input directory " << source_path;
      return EXIT_FAILURE;
    }
  }

  if (!additional_properties.empty()) {
    CHECK_EQ(0, access(additional_properties.c_str(), R_OK));
    source_build_info->SetAdditionalProperties(additional_properties);
  }

  if (!oem_settings.empty()) {
    CHECK_EQ(0, access(oem_settings.c_str(), R_OK));
    source_build_info->SetOemSettings(oem_settings);
  }

  Updater updater(std::make_unique<SimulatorRuntime>(source_build_info.get()));
  if (!updater.Init(cmd_pipe.release(), package_name, false)) {
    return EXIT_FAILURE;
  }

  if (!updater.RunUpdate()) {
    return EXIT_FAILURE;
  }

  LOG(INFO) << "\nscript succeeded, result: " << updater.GetResult();

  return 0;
}
