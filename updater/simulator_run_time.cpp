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

#include "updater/updater_run_time.h"

#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>
#include <ext4_utils/wipe.h>
#include <selinux/label.h>
#include <tune2fs.h>

#include "otautil/mounts.h"
#include "otautil/sysutil.h"

std::string SimulatorRunTime::GetProperty(const std::string& key,
                                          const std::string& default_value) const {
  return source_->GetProperty(key, default_value);
}

int SimulatorRunTime::Mount(const std::string& /* location */, const std::string& mount_point,
                            const std::string& /* fs_type */,
                            const std::string& /* mount_options */) {
  mounted_partitions_.insert(mount_point);
  return 0;
}

bool SimulatorRunTime::IsMounted(const std::string& mount_point) const {
  return mounted_partitions_.find(mount_point) != mounted_partitions_.end();
}

std::pair<bool, int> SimulatorRunTime::Unmount(const std::string& mount_point) {
  if (!IsMounted(mount_point)) {
    return { false, -1 };
  }

  mounted_partitions_.erase(mount_point);
  return { true, 0 };
}

int SimulatorRunTime::RunProgram(const std::vector<std::string>& args) const {
  LOG(INFO) << "Running program with args " << android::base::Join(args, " ");
  return 0;
}

int SimulatorRunTime::Tune2Fs(const std::vector<std::string>& args) const {
  LOG(INFO) << "Running Tune2Fs with args " << android::base::Join(args, " ");
  return 0;
}

bool SimulatorRunTime::WipeBlockDevice(const std::string& filename, size_t /*len*/) const {
  LOG(INFO) << "SKip wiping block device " << filename;
  return true;
}

bool SimulatorRunTime::ReadFileToString(const std::string& filename,
                                        std::string* /*content*/) const {
  LOG(INFO) << "SKip reading filename " << filename;
  return true;
}

bool SimulatorRunTime::WriteStringToFile(const std::string& content,
                                         const std::string& filename) const {
  LOG(INFO) << "SKip writing content " << content << " to file " << filename;
  return true;
}

std::string SimulatorRunTime::FindBlockDeviceName(const std::string& name) const {
  return source_->FindBlockDeviceName(name);
}
