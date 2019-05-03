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

#pragma once

#include <stdio.h>

#include <memory>

#include <ziparchive/zip_archive.h>

#include "otautil/error_code.h"
#include "otautil/sysutil.h"

struct selabel_handle;

class Updater {
 public:
  ~Updater();

  bool Init(int fd, const std::string& package_filename, struct selabel_handle* sehandle);

  bool RunUpdate(bool is_retry);

  FILE* cmd_pipe() const {
    return cmd_pipe_.get();
  }
  ZipArchiveHandle package_zip() const {
    return ota_package_handle_;
  };
  uint8_t* package_zip_addr() const {
    return mapped_ota_package_.addr;
  };
  struct selabel_handle* sehandle() const {
    return sehandle_;
  }

 protected:
  // Where in the package we expect to find the edify script to execute.
  // (Note it's "updateR-script", not the older "update-script".)
  static constexpr const char* SCRIPT_NAME = "META-INF/com/google/android/updater-script";

  bool ReadEntryToString(ZipArchiveHandle za, const std::string& name, std::string* content);

  void ParseAndReportErrorCode(const std::string& error_message);

  MemMapping mapped_ota_package_;
  ZipArchiveHandle ota_package_handle_{ nullptr };
  std::string updater_script_;

  std::unique_ptr<FILE, decltype(&fclose)> cmd_pipe_{ nullptr, fclose };
  struct selabel_handle* sehandle_{ nullptr };

  std::string result_;
  ErrorCode error_code_{ kNoError };
  CauseCode cause_code_{ kNoCause };
};
