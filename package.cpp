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

#include "package.h"

#include <android-base/logging.h>
#include <android-base/stringprintf.h>
#include <openssl/sha.h>

#include "otautil/error_code.h"

#include <functional>

static constexpr size_t MiB = 1024 * 1024;

// Helper function to calculate hash. The caller needs to provide |hash_update_func| to update
// both SHA_CTX and SHA256_CTX for a given range of data.
static bool CalculateHashFromOffsetWithHashUpdateFunction(
    std::map<std::string, std::vector<uint8_t>>* digest_map, uint64_t length, uint64_t start,
    uint64_t package_size, const std::function<void(float frac)>& set_progress,
    const std::function<void(SHA_CTX* sha1_ctx, SHA256_CTX* sha256_ctx, uint64_t offset,
                             uint64_t size)>& hash_update_func) {
  if (length > package_size || start > package_size - length) {
    LOG(ERROR) << "Out of bound read, offset: " << start << ", size: " << length
               << ", total package_size: " << package_size;
    return false;
  }

  // We expect the digest_map to have the format "name: digest". Then we will compute and update
  // the digest field for all provided names.
  bool need_sha1 = digest_map->find("sha1") != digest_map->end();
  bool need_sha256 = digest_map->find("sha256") != digest_map->end();

  SHA_CTX sha1_ctx;
  SHA256_CTX sha256_ctx;
  SHA1_Init(&sha1_ctx);
  SHA256_Init(&sha256_ctx);

  double frac = -1.0;
  uint64_t so_far = 0;
  while (so_far < length) {
    size_t read_size = std::min<size_t>(length - so_far, 16 * MiB);

    // Set the context to nullptr if we don't need them.
    SHA_CTX* sha1_ctx_ptr = need_sha1 ? &sha1_ctx : nullptr;
    SHA256_CTX* sha256_ctx_ptr = need_sha256 ? &sha256_ctx : nullptr;
    hash_update_func(sha1_ctx_ptr, sha256_ctx_ptr, start + so_far, read_size);

    so_far += read_size;

    double f = so_far / static_cast<double>(length);
    if (f > frac + 0.02 || read_size == so_far) {
      set_progress(f);
      frac = f;
    }
  }

  if (need_sha1) {
    std::vector<uint8_t> sha1(SHA_DIGEST_LENGTH);
    SHA1_Final(sha1.data(), &sha1_ctx);
    digest_map->at("sha1") = std::move(sha1);
  }

  if (need_sha256) {
    std::vector<uint8_t> sha256(SHA256_DIGEST_LENGTH);
    SHA256_Final(sha256.data(), &sha256_ctx);
    digest_map->at("sha256") = std::move(sha256);
  }

  return true;
}

PackageFromMemory::PackageFromMemory(std::vector<uint8_t> content,
                                     std::function<void(float)> set_progress)
    : addr_(nullptr),
      package_size_(0),
      package_content_(std::move(content)),
      path_("unknown"),
      zip_handle_(nullptr),
      set_progress_(std::move(set_progress)) {
  CHECK(!package_content_.empty());
}

PackageFromMemory::~PackageFromMemory() {
  if (zip_handle_) {
    CloseArchive(zip_handle_);
  }
}

bool PackageFromMemory::Init() {
  if (!package_content_.empty()) {
    addr_ = package_content_.data();
    package_size_ = package_content_.size();
    return true;
  }

  if (!map_.MapFile(path_)) {
    LOG(ERROR) << "failed to map file";
    log_buffer_.push_back(android::base::StringPrintf("error: %d", kMapFileFailure));
    return false;
  }

  addr_ = map_.addr;
  package_size_ = map_.length;
  return true;
}

bool PackageFromMemory::ReadFromOffset(uint8_t* data, uint64_t byte_count, uint64_t offset) {
  if (byte_count > package_size_ || offset > package_size_ - byte_count) {
    LOG(ERROR) << "Out of bound read, offset: " << offset << ", size: " << byte_count
               << ", total package_size: " << package_size_;
    return false;
  }
  memcpy(data, addr_ + offset, byte_count);
  return true;
}

bool PackageFromMemory::CalculateHashFromOffset(
    std::map<std::string, std::vector<uint8_t>>* digest_map, uint64_t length, uint64_t start) {
  auto hash_update_func = [this](SHA_CTX* sha1_ctx, SHA256_CTX* sha256_ctx, uint64_t offset,
                                 uint64_t size) {
    if (sha1_ctx) {
      SHA1_Update(sha1_ctx, addr_ + offset, size);
    }
    if (sha256_ctx) {
      SHA256_Update(sha256_ctx, addr_ + offset, size);
    }
  };

  return CalculateHashFromOffsetWithHashUpdateFunction(
      digest_map, length, start, package_size_,
      std::bind(&PackageFromMemory::SetProgress, this, std::placeholders::_1), hash_update_func);
}

void PackageFromMemory::SetProgress(float progress) {
  if (set_progress_) {
    set_progress_(progress);
  }
}

ZipArchiveHandle PackageFromMemory::GetZipArchiveHandle() {
  if (zip_handle_) {
    return zip_handle_;
  }

  if (auto err = OpenArchiveFromMemory(const_cast<uint8_t*>(addr_), package_size_, path_.c_str(),
                                       &zip_handle_);
      err != 0) {
    LOG(ERROR) << "Can't open " << path_ << " : " << ErrorCodeString(err);
    log_buffer_.push_back(android::base::StringPrintf("error: %d", kZipOpenFailure));
    return nullptr;
  }

  return zip_handle_;
}