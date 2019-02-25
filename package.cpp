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

// This class wraps the package in memory, i.e. a memory mapped package, or a package loaded
// to a string/vector.
class MemoryPackage : public Package {
 public:
  ~MemoryPackage() override;

  // Constructs the class from a file. We will memory maps the file later.
  MemoryPackage(const std::string& path, std::unique_ptr<MemMapping> map,
                const std::function<void(float)>& set_progress);

  // Constructs the class from the package bytes in |content|.
  MemoryPackage(std::vector<uint8_t> content, const std::function<void(float)>& set_progress);

  // Memory maps the package file if necessary. Initializes the start address and size of the
  // package.

  uint64_t GetPackageSize() override {
    return package_size_;
  }

  bool ReadFromOffset(uint8_t* data, uint64_t byte_count, uint64_t offset) override;

  ZipArchiveHandle GetZipArchiveHandle() override;

  bool UpdateHashFromOffset(SHA_CTX* sha1_ctx, SHA256_CTX* sha256_ctx, uint64_t length,
                            uint64_t start) override;

 private:
  const uint8_t* addr_;    // Start address of the package in memory.
  uint64_t package_size_;  // Package size in bytes.

  // The memory mapped package.
  std::unique_ptr<MemMapping> map_;
  // A copy of the package content, valid only if we create the class with the exact bytes of
  // the package.
  std::vector<uint8_t> package_content_;
  // The physical path to the package, "unknown" if we create the class with the package content.
  std::string path_;

  // The ZipArchiveHandle of the package.
  ZipArchiveHandle zip_handle_;
};

// TODO(xunchang) Implement the PackageFromFd.

void Package::SetProgress(float progress) {
  if (set_progress_) {
    set_progress_(progress);
  }
}

// Helper function to calculate hash. The caller needs to provide |hash_update_func| to update
// both SHA_CTX and SHA256_CTX for a given range of data.
bool Package::UpdateHashFromOffsetWithHashFunction(
    uint64_t length, uint64_t start,
    const std::function<void(uint64_t offset, uint64_t size)>& sha1_update_func,
    const std::function<void(uint64_t offset, uint64_t size)>& sha256_update_func) {
  uint64_t package_size = GetPackageSize();

  if (length > package_size || start > package_size - length) {
    LOG(ERROR) << "Out of bound read, offset: " << start << ", size: " << length
               << ", total package_size: " << package_size;
    return false;
  }

  double frac = -1.0;
  uint64_t so_far = 0;
  while (so_far < length) {
    size_t read_size = std::min<size_t>(length - so_far, 16 * MiB);

    sha1_update_func(start + so_far, read_size);
    sha256_update_func(start + so_far, read_size);

    so_far += read_size;

    double f = so_far / static_cast<double>(length);
    if (f > frac + 0.02 || read_size == so_far) {
      SetProgress(f);
      frac = f;
    }
  }

  return true;
}

std::unique_ptr<Package> Package::CreateMemoryPackage(
    const std::string& path, const std::function<void(float)>& set_progress) {
  std::unique_ptr<MemMapping> mmap = std::make_unique<MemMapping>();
  if (!mmap->MapFile(path)) {
    LOG(ERROR) << "failed to map file";
    return nullptr;
  }

  return std::make_unique<MemoryPackage>(path, std::move(mmap), set_progress);
}

std::unique_ptr<Package> Package::CreateMemoryPackage(
    std::vector<uint8_t> content, const std::function<void(float)>& set_progress) {
  return std::make_unique<MemoryPackage>(std::move(content), set_progress);
}

MemoryPackage::MemoryPackage(const std::string& path, std::unique_ptr<MemMapping> map,
                             const std::function<void(float)>& set_progress)
    : map_(std::move(map)), path_(path), zip_handle_(nullptr) {
  addr_ = map_->addr;
  package_size_ = map_->length;
  set_progress_ = set_progress;
}

MemoryPackage::MemoryPackage(std::vector<uint8_t> content,
                             const std::function<void(float)>& set_progress)
    : package_content_(std::move(content)), path_("unknown"), zip_handle_(nullptr) {
  CHECK(!package_content_.empty());
  addr_ = package_content_.data();
  package_size_ = package_content_.size();
  set_progress_ = set_progress;
}

MemoryPackage::~MemoryPackage() {
  if (zip_handle_) {
    CloseArchive(zip_handle_);
  }
}

bool MemoryPackage::ReadFromOffset(uint8_t* data, uint64_t byte_count, uint64_t offset) {
  if (byte_count > package_size_ || offset > package_size_ - byte_count) {
    LOG(ERROR) << "Out of bound read, offset: " << offset << ", size: " << byte_count
               << ", total package_size: " << package_size_;
    return false;
  }
  memcpy(data, addr_ + offset, byte_count);
  return true;
}

bool MemoryPackage::UpdateHashFromOffset(SHA_CTX* sha1_ctx, SHA256_CTX* sha256_ctx, uint64_t length,
                                         uint64_t start) {
  auto sha1_update_func = [sha1_ctx, this](uint64_t offset, uint64_t size) {
    if (sha1_ctx) {
      SHA1_Update(sha1_ctx, addr_ + offset, size);
    }
  };

  auto sha256_update_func = [sha256_ctx, this](uint64_t offset, uint64_t size) {
    if (sha256_ctx) {
      SHA256_Update(sha256_ctx, addr_ + offset, size);
    }
  };

  return UpdateHashFromOffsetWithHashFunction(length, start, sha1_update_func, sha256_update_func);
}

ZipArchiveHandle MemoryPackage::GetZipArchiveHandle() {
  if (zip_handle_) {
    return zip_handle_;
  }

  if (auto err = OpenArchiveFromMemory(const_cast<uint8_t*>(addr_), package_size_, path_.c_str(),
                                       &zip_handle_);
      err != 0) {
    LOG(ERROR) << "Can't open " << path_ << " : " << ErrorCodeString(err);
    return nullptr;
  }

  return zip_handle_;
}
