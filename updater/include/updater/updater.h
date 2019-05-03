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
#include <string>

#include <ziparchive/zip_archive.h>

#include "edify/expr.h"
#include "otautil/error_code.h"
#include "otautil/sysutil.h"

struct selabel_handle;

class Updater {
 public:
  ~Updater();

  // Memory maps the the OTA package and opens it as a zip file. Also sets up the command pipe and
  // selabel handle.
  bool Init(int fd, const std::string& package_filename, struct selabel_handle* sehandle);

  // Parses and evaluates the updater-script in the ota package. Reports the error code if the
  // evaluation fails.
  bool RunUpdate(bool is_retry);

  ZipArchiveHandle ota_package_handle() const {
    return ota_package_handle_;
  };
  struct selabel_handle* sehandle() const {
    return sehandle_;
  }
  std::string result() const {
    return result_;
  }

  FILE* GetCommandPipe() const {
    return cmd_pipe_.get();
  }
  uint8_t* GetOTAPackageZipAddress() const {
    return mapped_ota_package_.addr;
  };
  ErrorCode GetErrorCode() const {
    return state_ ? state_->error_code : kNoError;
  }
  CauseCode GetCauseCode() const {
    return state_ ? state_->cause_code : kNoCause;
  }

 private:
  friend class UpdaterTest;
  // Where in the package we expect to find the edify script to execute.
  // (Note it's "updateR-script", not the older "update-script".)
  static constexpr const char* SCRIPT_NAME = "META-INF/com/google/android/updater-script";

  // Reads the entry |name| in the zip archive and put the result in |content.|
  bool ReadEntryToString(ZipArchiveHandle za, const std::string& entry_name, std::string* content);

  // Parses the error code embedded in state_->errmsg; and reports the error code and cause code.
  void ParseAndReportErrorCode();

  MemMapping mapped_ota_package_;
  ZipArchiveHandle ota_package_handle_{ nullptr };
  std::string updater_script_;

  std::unique_ptr<FILE, decltype(&fclose)> cmd_pipe_{ nullptr, fclose };
  struct selabel_handle* sehandle_{ nullptr };

  std::string result_;
  std::unique_ptr<State> state_{ nullptr };
};
