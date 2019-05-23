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

#include <string>
#include <string_view>

#include <android-base/file.h>
#include <android-base/logging.h>

#include "otautil/error_code.h"
#include "otautil/paths.h"
#include "updater/blockimg.h"
#include "updater/install.h"
#include "updater/simulator_runtime.h"
#include "updater/target_files.h"
#include "updater/updater.h"

using namespace std::string_literals;

void Usage(std::string_view name) {
  LOG(INFO) << "Usage: " << name
            << "[oem-settings <oem property file>]"
               " source_target-file ota_package";
}

int main(int argc, char** argv) {
  // Write the logs to stdout.
  android::base::InitLogging(argv, &android::base::StderrLogger);

  std::string oem_settings;
  std::string source_target_file;
  std::string package_name;

  constexpr struct option OPTIONS[] = {
    { "oem-settings", required_argument, nullptr, 0 },
    { "source", required_argument, nullptr, 0 },
    { "ota-package", required_argument, nullptr, 0 },
    { nullptr, 0, nullptr, 0 },
  };

  int arg;
  int option_index;
  while ((arg = getopt_long(argc, argv, "", OPTIONS, &option_index)) != -1) {
    if (arg != 0) {
      LOG(ERROR) << "Invalid command argument";
      Usage(argv[0]);
      return 1;
    }
    auto option_name = OPTIONS[option_index].name;
    if (option_name == "oem-settings"s) {
      oem_settings = optarg;
    } else if (option_name == "source"s) {
      source_target_file = optarg;
    } else if (option_name == "ota-package"s) {
      package_name = optarg;
    } else {
      Usage(argv[0]);
      return 1;
    }
  }

  CHECK(!source_target_file.empty());
  CHECK(!package_name.empty());

  // Configure edify's functions.
  RegisterBuiltins();
  RegisterInstallFunctions();
  RegisterBlockImageFunctions();

  TemporaryFile temp_saved_source;
  TemporaryFile temp_last_command;
  TemporaryDir temp_stash_base;

  Paths::Get().set_cache_temp_source(temp_saved_source.path);
  Paths::Get().set_last_command_file(temp_last_command.path);
  Paths::Get().set_stash_directory_base(temp_stash_base.path);

  TemporaryFile cmd_pipe;

  TemporaryDir source_temp_dir;
  TargetFiles source(source_target_file, source_temp_dir.path);
  if (!source.Parse()) {
    LOG(ERROR) << "Failed to extract source images";
    return 1;
  }

  Updater updater(std::make_unique<SimulatorRuntime>(&source, std::move(oem_settings)));
  if (!updater.Init(cmd_pipe.release(), package_name, false)) {
    return 1;
  }

  if (!updater.RunUpdate()) {
    return 1;
  }

  LOG(INFO) << "\nscript succeeded, result: " << updater.GetResult();

  return 0;
}
