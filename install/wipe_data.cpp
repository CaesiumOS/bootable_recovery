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

#include "install/wipe_data.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <functional>
#include <vector>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <gki/restore.h>

#include "install/install.h"
#include "install/snapshot_utils.h"
#include "otautil/dirutil.h"
#include "private/setup_commands.h"
#include "recovery_ui/ui.h"
#include "recovery_utils/logging.h"
#include "recovery_utils/roots.h"

constexpr const char* CACHE_ROOT = "/cache";
constexpr const char* DATA_ROOT = "/data";
constexpr const char* METADATA_ROOT = "/metadata";

namespace {

class FactoryGkiInstallablePackage : public InstallablePackageInterface {
 public:
  FactoryGkiInstallablePackage(const std::string& payload_bin_path,
                               const std::string& payload_properties_path)
      : payload_bin_path_(payload_bin_path), payload_properties_path_(payload_properties_path) {}
  InstallResult SetUpCommands(int /*retry_count*/, std::vector<std::string>* log_buffer,
                              android::base::unique_fd* pipe_read,
                              android::base::unique_fd* pipe_write,
                              std::vector<std::string>* args) {
    if (!android::base::Pipe(pipe_read, pipe_write, 0)) {
      PLOG(ERROR) << "Failed to create pipe for updater-recovery communication";
      log_buffer->push_back("Failed to create pipe for updater-recovery communication");
      return INSTALL_CORRUPT;
    }
    std::string payload_properties;
    if (!android::base::ReadFileToString(payload_properties_path_, &payload_properties)) {
      PLOG(ERROR) << "Unable to read payload properties from " << payload_properties_path_;
      log_buffer->push_back("Unable to read payload properties from " + payload_properties_path_);
      return INSTALL_CORRUPT;
    }
    *args = SetUpAbUpdateCommands(payload_bin_path_, 0, payload_properties, pipe_write->get());
    return INSTALL_SUCCESS;
  }
  std::string GetPathForLogging() const {
    return payload_bin_path_;
  }

 private:
  std::string payload_bin_path_;
  std::string payload_properties_path_;
};

class FactoryGkiRestorer : public android::gki::FactoryGkiRestorerInterface {
 public:
  FactoryGkiRestorer(RecoveryUI* ui) : ui_(ui) {}
  bool EnsurePathMounted(const std::string& path) override {
    return ensure_path_mounted(path) == 0;
  }
  bool EnsurePathUnmounted(const std::string& path) override {
    return ensure_path_unmounted(path) == 0;
  }
  android::base::Result<void> InstallPayload(const std::string& payload_bin_path,
                                             const std::string& payload_properties_path) override {
    bool wipe_cache = false;
    std::vector<std::string> log_buffer;
    const int retry_count = 1;
    int max_temprature = 0;
    InstallResult res =
        FactoryGkiInstallablePackage(payload_bin_path, payload_properties_path)
            .TryUpdateBinary(&wipe_cache, &log_buffer, retry_count, &max_temprature, ui_);
    if (res != InstallResult::INSTALL_SUCCESS) {
      return android::base::Error() << "Unable to install GKI APEX: " << res;
    }
    LOG(INFO) << android::base::Join(log_buffer, "\n");
    return {};
  }

 private:
  RecoveryUI* ui_;
};

}  // namespace

static bool EraseVolume(const char* volume, RecoveryUI* ui, bool convert_fbe) {
  bool is_cache = (strcmp(volume, CACHE_ROOT) == 0);
  bool is_data = (strcmp(volume, DATA_ROOT) == 0);

  ui->SetBackground(RecoveryUI::ERASING);
  ui->SetProgressType(RecoveryUI::INDETERMINATE);

  std::vector<saved_log_file> log_files;
  if (is_cache) {
    // If we're reformatting /cache, we load any past logs (i.e. "/cache/recovery/last_*") and the
    // current log ("/cache/recovery/log") into memory, so we can restore them after the reformat.
    log_files = ReadLogFilesToMemory();
  }

  ui->Print("Formatting %s...\n", volume);

  ensure_path_unmounted(volume);

  int result;
  if (is_data && convert_fbe) {
    constexpr const char* CONVERT_FBE_DIR = "/tmp/convert_fbe";
    constexpr const char* CONVERT_FBE_FILE = "/tmp/convert_fbe/convert_fbe";
    // Create convert_fbe breadcrumb file to signal init to convert to file based encryption, not
    // full disk encryption.
    if (mkdir(CONVERT_FBE_DIR, 0700) != 0) {
      PLOG(ERROR) << "Failed to mkdir " << CONVERT_FBE_DIR;
      return false;
    }
    FILE* f = fopen(CONVERT_FBE_FILE, "wbe");
    if (!f) {
      PLOG(ERROR) << "Failed to convert to file encryption";
      return false;
    }
    fclose(f);
    result = format_volume(volume, CONVERT_FBE_DIR);
    remove(CONVERT_FBE_FILE);
    rmdir(CONVERT_FBE_DIR);
  } else {
    result = format_volume(volume);
  }

  if (is_cache) {
    RestoreLogFilesAfterFormat(log_files);
  }

  return (result == 0);
}

bool WipeCache(RecoveryUI* ui, const std::function<bool()>& confirm_func) {
  bool has_cache = volume_for_mount_point("/cache") != nullptr;
  if (!has_cache) {
    ui->Print("No /cache partition found.\n");
    return false;
  }

  if (confirm_func && !confirm_func()) {
    return false;
  }

  ui->Print("\n-- Wiping cache...\n");
  bool success = EraseVolume("/cache", ui, false);
  ui->Print("Cache wipe %s.\n", success ? "complete" : "failed");
  return success;
}

bool WipeData(Device* device, bool convert_fbe) {
  RecoveryUI* ui = device->GetUI();
  ui->Print("\n-- Wiping data...\n");

  if (!FinishPendingSnapshotMerges(device)) {
    ui->Print("Unable to check update status or complete merge, cannot wipe partitions.\n");
    return false;
  }

  if (auto res = FactoryGkiRestorer(ui).Restore(); !res.ok()) {
    ui->Print("Unable to restore factory GKI, cannot wipe partitions: %s\n",
              res.error().message().c_str());
    return false;
  }

  bool success = device->PreWipeData();
  if (success) {
    success &= EraseVolume(DATA_ROOT, ui, convert_fbe);
    bool has_cache = volume_for_mount_point("/cache") != nullptr;
    if (has_cache) {
      success &= EraseVolume(CACHE_ROOT, ui, false);
    }
    if (volume_for_mount_point(METADATA_ROOT) != nullptr) {
      success &= EraseVolume(METADATA_ROOT, ui, false);
    }
  }
  if (success) {
    success &= device->PostWipeData();
  }
  ui->Print("Data wipe %s.\n", success ? "complete" : "failed");
  return success;
}
