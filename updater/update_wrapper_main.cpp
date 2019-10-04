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

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <string>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/strings.h>
#include <ziparchive/zip_archive.h>

#include <otautil/paths.h>
#include <otautil/sysutil.h>

static bool ExtractZipEntryToPath(ZipArchiveHandle zip, ZipEntry* entry,
                                  std::string_view entry_name, std::string_view dest, mode_t mode) {
  unlink(std::string(dest).c_str());
  android::base::unique_fd fd(
      open(std::string(dest).c_str(), O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, mode));
  if (fd == -1) {
    PLOG(ERROR) << "Failed to create " << dest;
    return false;
  }

  if (auto error = ExtractEntryToFile(zip, entry, fd); error != 0) {
    LOG(ERROR) << "Failed to extract " << entry_name << ": " << ErrorCodeString(error);
    return false;
  }

  return true;
}

// Extracts all the dynamic libraries carried by |zip| into |library_directory|.
static bool ExtractDynamicLibrariesToPath(ZipArchiveHandle zip,
                                          std::string_view library_directory) {
  if (access(std::string(library_directory).c_str(), W_OK) != 0) {
    PLOG(ERROR) << "Failed to access the library directory for write " << library_directory;
    return false;
  }

  constexpr const char* DYNAMIC_LIBRARIES_PATH = "META-INF/com/google/android/libs/";
  void* cookie;
  auto ret = StartIteration(zip, &cookie, DYNAMIC_LIBRARIES_PATH, ".so");
  if (ret != 0) {
    LOG(ERROR) << "Failed to start iterating zip entries: " << ErrorCodeString(ret);
    return false;
  }
  std::unique_ptr<void, decltype(&EndIteration)> guard(cookie, EndIteration);

  ZipEntry library_entry;
  std::string_view name;
  while (Next(cookie, &library_entry, &name) == 0) {
    auto base_name = android::base::Basename(std::string(name));
    std::string dest_path = std::string(library_directory) + '/' + base_name;
    if (!ExtractZipEntryToPath(zip, &library_entry, name, dest_path, 0755)) {
      return false;
    }
    LOG(DEBUG) << "Extracted " << name << " to " << library_directory;
  }

  // Double check we can access the libcrypto shared library.
  std::string libcrypto_path = Paths::Get().temporary_library_dir() + "/libcrypto.so";
  if (access(libcrypto_path.c_str(), X_OK) != 0) {
    PLOG(ERROR) << "Failed to access " << libcrypto_path;
    return false;
  }

  return true;
}

static bool ExtractUpdaterAndLibraries(ZipArchiveHandle zip) {
  constexpr const char* UPDATE_BINARY_NAME = "META-INF/com/google/android/update-binary";
  ZipEntry binary_entry;
  if (FindEntry(zip, UPDATE_BINARY_NAME, &binary_entry) != 0) {
    LOG(ERROR) << "Failed to find update binary " << UPDATE_BINARY_NAME;
    return false;
  }

  const std::string binary_core = Paths::Get().temporary_update_core();
  if (!ExtractZipEntryToPath(zip, &binary_entry, UPDATE_BINARY_NAME, binary_core, 0755)) {
    return false;
  }

  if (auto extract_status =
          ExtractDynamicLibrariesToPath(zip, Paths::Get().temporary_library_dir());
      !extract_status) {
    LOG(ERROR) << "Failed to extract shared libraries";
    return false;
  }

  return true;
}

int main(int argc, char** argv) {
  // Various things log information to stdout or stderr more or less at random (though we've tried
  // to standardize on stdout).  The log file makes more sense if buffering is turned off so things
  // appear in the right order.
  setbuf(stdout, nullptr);
  setbuf(stderr, nullptr);

  // We don't have logcat yet under recovery. Update logs will always be written to stdout
  // (which is redirected to recovery.log).
  android::base::InitLogging(
      argv, [](android::base::LogId, android::base::LogSeverity, const char*, const char*,
               unsigned int, const char* message) { fprintf(stdout, "%s\n", message); });

  if (argc != 4 && argc != 5) {
    LOG(ERROR) << "unexpected number of arguments: " << argc;
    return EXIT_FAILURE;
  }

  std::string package_name = argv[3];
  ZipArchiveHandle zip;
  if (auto ret = OpenArchive(package_name.c_str(), &zip); ret != 0) {
    LOG(ERROR) << "failed to open source target file " << package_name << ": "
               << ErrorCodeString(ret);
    return EXIT_FAILURE;
  }

  setenv("TMPDIR", "/tmp", 0);
  TemporaryDir temp_library_directory;
  Paths::Get().set_temporary_library_dir(temp_library_directory.path);
  if (!ExtractUpdaterAndLibraries(zip)) {
    LOG(ERROR) << "Failed to extract the updater or the libraries.";
    CloseArchive(zip);
    return EXIT_FAILURE;
  }
  CloseArchive(zip);

  std::vector<std::string> cmd = {
    Paths::Get().temporary_update_core(),
  };
  cmd.insert(cmd.end(), argv + 1, argv + argc);
  auto cmd_args = StringVectorToNullTerminatedArray(cmd);

  std::vector<std::string> env = {
    "LD_LIBRARY_PATH=" + Paths::Get().temporary_library_dir(),
  };
  auto env_args = StringVectorToNullTerminatedArray(env);

  execve(cmd_args[0], cmd_args.data(), env_args.data());
  PLOG(ERROR) << "Failed to execute " << cmd_args[0];

  return EXIT_FAILURE;
}
