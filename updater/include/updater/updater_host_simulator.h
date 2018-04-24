/*
 * Copyright (C) 2018 The Android Open Source Project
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
#ifndef _UPDATER_UPDATER_HOST_SIMULATOR_H_
#define _UPDATER_UPDATER_HOST_SIMULATOR_H_

#include <list>
#include <string>
#include <unordered_map>

#include <android-base/test_utils.h>
#include <gtest/gtest_prod.h>
#include <ziparchive/zip_archive.h>

#include "otautil/SysUtil.h"
#include "otautil/error_code.h"
#include "updater/updater.h"

// A wrapper class for update simulation; it reads necessary files from the source target-file,
// mocks the source device, and runs supported commands embedded in the updater script  on the host.
// If the simulation fails, it will set the error_code and cause_code properly.
// TODO(xunchang) Compare the updated images with the target image.
class UpdaterSimulator {
 public:
  UpdaterSimulator(const std::string& src_path, const std::string& tgt_path,
                   const std::string& ota_path, const std::string& temp_dir)
      : src_tf_path_(src_path),
        tgt_tf_path_(tgt_path),
        ota_package_path_(ota_path),
        work_dir_(temp_dir),
        error_code_(ErrorCode::kNoError),
        cause_code_(CauseCode::kNoCause) {}

  UpdaterSimulator(const std::string& src_path,
                   const std::string& ota_path, const std::string& temp_dir)
      : src_tf_path_(src_path),
        tgt_tf_path_(""),
        ota_package_path_(ota_path),
        work_dir_(temp_dir),
        error_code_(ErrorCode::kNoError),
        cause_code_(CauseCode::kNoCause) {}

  ~UpdaterSimulator();

  // This function unpacks the source target-file, mocks the source device and maps the ota
  // package to memory. The caller should call Init() first before calling SimulateUpdate().
  bool Init();

  // This is the function to actually run the updater. It applies the update from |ota_package_name|
  // to the source build defined in |src_tf_name|. Return true if the update succeeds on the mocked
  // device, and false otherwise.
  bool SimulateUpdate();

  bool ValidateUpdatedPartition() {return true;}

  // Getter functions.
  ErrorCode error_code() const {
    return error_code_;
  }
  CauseCode cause_code() const {
    return cause_code_;
  }

  // Convert a sparse image opened in |input_fd| to the raw image file opened in |output_fd|.
  static bool SimgToImg(int input_fd, int output_fd);

  // Parse the system property in |prop_content|, (e.g. ro.product.name=angler); and put the parsed
  // key, value pairs in the |props_map|.
  static bool ParseSystemProperty(const std::string& prop_content,
                                  std::unordered_map<std::string, std::string>* props_map);

  // Parse the |fstab| for { blockdev_name, mount_point, fs_type }; and output the result into
  // |partition_info|.
  static bool ParseFstab(const std::string& fstab,
                         std::vector<std::vector<std::string>>* partition_info);

  // Read the content of zip entry |arcname| to |content|.
  static bool ReadEntryToString(ZipArchiveHandle za, const std::string& arcname,
                                std::string* content);

  static bool GetFileSha1(int fd, std::string* sha1);

 private:
  friend class UpdaterHostSimulatorTest;
  FRIEND_TEST(UpdaterHostSimulatorTest, ExtractSourceImagesSmoke);
  FRIEND_TEST(UpdaterHostSimulatorTest, ExtractSourceImagesSmokeNoSystemImage);

  // Iterate over the |partition_info| and look for the corresponding image file in the source
  // target-file under "IMAGES/*.img". If found, extract the image to a temporary file; and put
  // the mapping of blockdev_name:temp_file_name in |blockdev_map_|. Otherwise, we will skip that
  // image for now. Return false if we cannot find the system image.
  bool ExtractSourceImages(const std::vector<std::vector<std::string>>& partition_info);

  // Prepare a fake source device for update simulation from the source target file. It will
  // * Parse the build props in /SYSTEM/build.prop
  // * Parse the fstab for the block device information.
  // * Create a list of temp files to mock the block devices.
  bool MockSourceDeviceFromTargetFiles();

  bool ValidateBlockDevice(const std::string& blockdev_name);

  std::string src_tf_path_;       // path of the source target-file
  std::string tgt_tf_path_;       // path of the source target-file
  std::string ota_package_path_;  // path of the ota update package
  std::string work_dir_;          // path to store all the temp files.

  ZipArchiveHandle src_tf_handle_{ nullptr };
  ZipArchiveHandle tgt_tf_handle_{ nullptr };
  MemMapping mapped_ota_package_;
  ZipArchiveHandle ota_package_handle_{ nullptr };

  // A map to mock the system properties.
  std::unordered_map<std::string, std::string> build_props_;
  // Mock the block device on source build by mapping the blockdev_name to the MockedBlockDevice
  // class.
  std::unordered_map<std::string, MockedBlockDevice> blockdev_map_;
  // Place holder for the created temp files to help simulation.
  std::list<TemporaryFile> temp_files_;

  ErrorCode error_code_;  // error code returned by the updater
  CauseCode cause_code_;  // cause code returned by the updater
};

#endif  // _UPDATER_UPDATER_HOST_SIMULATOR_H_
