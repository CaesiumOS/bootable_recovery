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
#include <ziparchive/zip_archive.h>

struct selabel_handle;

class UpdaterInfo {
 public:
  UpdaterInfo(FILE* cmd_pipe, ZipArchiveHandle package_zip, uint8_t* package_zip_addr,
              selabel_handle* sehandle)
      : cmd_pipe_(cmd_pipe),
        package_zip_(package_zip),
        package_zip_addr_(package_zip_addr),
        sehandle_(sehandle) {}

  UpdaterInfo() = default;

  FILE* cmd_pipe() const {
    return cmd_pipe_;
  }
  ZipArchiveHandle package_zip() const {
    return package_zip_;
  };
  uint8_t* package_zip_addr() const {
    return package_zip_addr_;
  };
  struct selabel_handle* sehandle() const {
    return sehandle_;
  }

 private:
  FILE* cmd_pipe_{ nullptr };

  ZipArchiveHandle package_zip_{ nullptr };
  uint8_t* package_zip_addr_{ nullptr };

  struct selabel_handle* sehandle_{ nullptr };
};
