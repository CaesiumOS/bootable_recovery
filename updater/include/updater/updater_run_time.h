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

#pragma once

#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

struct selabel_handle;
struct Partition;

class UpdaterRunTimeBase {
 public:
  virtual ~UpdaterRunTimeBase() = default;

  virtual bool IsSimulator() const = 0;

  virtual std::string GetProperty(const std::string& key,
                                  const std::string& default_value) const = 0;

  virtual std::string FindBlockDeviceName(const std::string& name) const = 0;

  virtual int Mount(const std::string& location, const std::string& mount_point,
                    const std::string& fs_type, const std::string& mount_options) = 0;

  virtual bool IsMounted(const std::string& mount_point) const = 0;

  virtual std::pair<bool, int> Unmount(const std::string& mount_point) = 0;

  virtual bool ReadFileToString(const std::string& filename, std::string* content) const = 0;

  virtual bool WriteStringToFile(const std::string& content, const std::string& filename) const = 0;

  virtual int WipeBlockDevice(const std::string& filename, size_t len) const = 0;

  virtual int RunProgram(const std::vector<std::string>& args, bool is_vfork) const = 0;

  virtual int Tune2Fs(const std::vector<std::string>& args) const = 0;
};

class UpdaterRunTime : public UpdaterRunTimeBase {
 public:
  explicit UpdaterRunTime(struct selabel_handle* sehandle) : sehandle_(sehandle) {}
  ~UpdaterRunTime() override = default;

  bool IsSimulator() const override {
    return false;
  }

  std::string GetProperty(const std::string& key, const std::string& default_value) const override;
  std::string FindBlockDeviceName(const std::string& name) const override;

  int Mount(const std::string& location, const std::string& mount_point, const std::string& fs_type,
            const std::string& mount_options) override;
  bool IsMounted(const std::string& mount_point) const override;
  std::pair<bool, int> Unmount(const std::string& mount_point) override;

  bool ReadFileToString(const std::string& filename, std::string* content) const override;
  bool WriteStringToFile(const std::string& content, const std::string& filename) const override;

  int WipeBlockDevice(const std::string& filename, size_t len) const override;
  int RunProgram(const std::vector<std::string>& args, bool is_vfork) const override;
  int Tune2Fs(const std::vector<std::string>& args) const override;

 private:
  struct selabel_handle* sehandle_{ nullptr };
};
