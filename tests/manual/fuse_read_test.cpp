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

#include <inttypes.h>

#include <android-base/file.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include "fuse_sdcard_provider.h"
#include "install.h"
#include "otautil/print_sha1.h"

static void get_file_sha1(const std::string& path, uint64_t file_size, std::string* result) {
  SHA_CTX ctx;
  SHA1_Init(&ctx);

  android::base::unique_fd fd(open(path.c_str(), O_RDONLY));
  ASSERT_NE(-1, fd);

  char buffer[32768];
  uint64_t remaining = file_size;
  while (remaining > 0) {
    uint64_t to_read = std::min<uint64_t>(remaining, sizeof(buffer));
    ASSERT_TRUE(android::base::ReadFully(fd, &buffer, to_read));
    SHA1_Update(&ctx, buffer, to_read);

    remaining -= to_read;
  }
  uint8_t digest[SHA_DIGEST_LENGTH];
  SHA1_Final(digest, &ctx);

  *result = print_sha1(digest);
}

TEST(FuseBlockMapTest, read_file_through_fuse) {
  std::string path = "/data/local/tmp/test_package.zip";

  struct stat sb;
  ASSERT_EQ(0, stat(path.c_str(), &sb));
  uint64_t file_size = sb.st_size;

  std::vector<std::string> lines = {
    path,
    android::base::StringPrintf("%" PRIu64 " 4096", file_size),
    "1",
    android::base::StringPrintf("0 %" PRIu64 "", (file_size - 1) / 4096 + 1),
  };
  TemporaryFile block_map;
  ASSERT_TRUE(android::base::WriteStringToFile(android::base::Join(lines, '\n'), block_map.path));

  std::string expected_sha1;
  get_file_sha1(path, file_size, &expected_sha1);

  auto read_func = [&expected_sha1, &file_size](const std::string& mount_point) {
    std::string package_name = mount_point + "/package.zip";

    std::string calculated;
    get_file_sha1(package_name, file_size, &calculated);

    return (expected_sha1 == calculated) ? INSTALL_SUCCESS : INSTALL_ERROR;
  };

  TemporaryDir mount_dir;
  ASSERT_EQ(INSTALL_SUCCESS,
            StartFuseAndInstallPackage(std::string("@") + block_map.path, mount_dir.path, 10,
                                       start_installation_fuse, read_func));
}