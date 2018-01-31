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
#ifndef _UPDATER_HOST_SIMULATOR_H_
#define _UPDATER_HOST_SIMULATOR_H_

#include <list>
#include <string>
#include <unordered_map>

#include <android-base/test_utils.h>
#include <ziparchive/zip_archive.h>

#include "otautil/error_code.h"

// Convert a sparse image file |simg_path| to the raw image file in |img_path|. The output path
// |img_path| should be created by the caller.
bool simg_to_img(const std::string& simg_path, const std::string& img_path);

// Parse the system property in |prop_content|, (e.g. ro.product.name=angler); and put the parsed
// key, value pairs in the |props_map|.
bool parse_system_property(const std::string& prop_content,
                           std::unordered_map<std::string, std::string>* props_map);

// Unzip the image files under /IMAGES/*.img from the source zip file into work_dir/IMAGES/*.
bool unzip_source_images(ZipArchiveHandle src_tf_handle, const std::string& work_dir);

// Parse the fstab contents in |fstab|; and create a temporary file for each block device based on
// its fs_type. Skip the block device if we don't have its corresponding image file under IMAGES/.
// Put the mapping of blockdev_name:temp_file_name in |file_map|.
bool mount_blockdev_to_temp_files(const std::string& fstab, const std::string& work_dir,
                                  std::unordered_map<std::string, std::string>* file_map,
                                  std::list<TemporaryFile>* temp_files);

// Read the content of zip entry |arcname| to |content|.
bool read_entry_to_string(ZipArchiveHandle za, const std::string& arcname, std::string* content);

// A wrapper class to set up the source target-files from input zip file. It will
// * Unzip the image files to work_dir.
// * Parse the build props in /SYSTEM/build.prop
// * Parse the fstab and create a list of temp files to mimic the block devices.
bool set_up_source_target_files(ZipArchiveHandle src_tf_handle, const std::string& work_dir,
                                std::unordered_map<std::string, std::string>* build_prop,
                                std::unordered_map<std::string, std::string>* file_map,
                                std::list<TemporaryFile>* temp_files);

// Main function to simulate the update. It applies the update from |ota_package_name| to
// the source build in |src_tf_name|.
bool simulate_update(const std::string& src_tf_name, const std::string& ota_package_name,
                     const std::string& work_dir, ErrorCode* error_code, CauseCode* cause_code);

#endif  // _UPDATER_HOST_SIMULATOR_H_
