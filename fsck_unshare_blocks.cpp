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

#include "fsck_unshare_blocks.h"

#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <memory>
#include <string>
#include <vector>

#include <android-base/properties.h>
#include <android-base/unique_fd.h>
#include <fstab/fstab.h>

#include "roots.h"

static bool copy_file(RecoveryUI* ui, const char* source, const char* dest) {
  android::base::unique_fd source_fd(open(source, O_RDONLY));
  if (source_fd < 0) {
    ui->Print("open %s failed: %s\n", source, strerror(errno));
    return false;
  }

  android::base::unique_fd dest_fd(open(dest, O_CREAT | O_WRONLY, S_IRWXU));
  if (dest_fd < 0) {
    ui->Print("open %s failed: %s\n", dest, strerror(errno));
    return false;
  }

  for (;;) {
    char buf[4096];
    ssize_t rv = read(source_fd, buf, sizeof(buf));
    if (rv < 0) {
      ui->Print("read failed: %s\n", strerror(errno));
      return false;
    }
    if (rv == 0) {
      break;
    }
    if (write(dest_fd, buf, rv) != rv) {
      ui->Print("write failed: %s\n", errno ? strerror(errno) : "unknown error");
      return false;
    }
  }
  return true;
}

static void run_e2fsck(RecoveryUI* ui, const std::string& partition) {
  Volume* volume = volume_for_mount_point(partition);
  if (!volume) {
    ui->Print("No fstab entry for %s, skipping.\n", partition.c_str());
    return;
  }

  ui->Print("Running e2fsck on device %s.\n", volume->blk_device);

  std::vector<std::string> args = { "/tmp/e2fsck.bin", "-p", "-E", "unshare_blocks",
                                    volume->blk_device };
  std::vector<char*> argv(args.size());
  std::transform(args.cbegin(), args.cend(), argv.begin(),
                 [](const std::string& arg) { return const_cast<char*>(arg.c_str()); });
  argv.push_back(nullptr);

  pid_t child;
  char* env[] = { nullptr };
  if (posix_spawn(&child, argv[0], nullptr, nullptr, argv.data(), env)) {
    ui->Print("posix_spawn failed: %s\n", strerror(errno));
    return;
  }

  int status = 0;
  int ret = TEMP_FAILURE_RETRY(waitpid(child, &status, 0));
  if (ret < 0) {
    ui->Print("waitpid failed: %s\n", strerror(errno));
    return;
  }
  if (!WIFEXITED(status)) {
    ui->Print("e2fsck exited abnormally: %d\n", status);
    return;
  }
  int returnCode = WEXITSTATUS(status);
  if (returnCode >= 8) {
    ui->Print("e2fsck could not unshare blocks: %d\n", returnCode);
    return;
  }

  ui->Print("Successfully unshared blocks on %s.\n", partition.c_str());
}

void do_fsck_unshare_blocks(RecoveryUI* ui) {
  // We will use tmpfs to copy and run e2fsck.
  if (ensure_path_mounted("/tmp") != 0) {
    ui->Print("failed to mount /tmp!");
    return;
  }

  // List of partitions we will try to e2fsck -E unshare_blocks.
  std::vector<std::string> partitions = { "/odm", "/oem", "/product", "/vendor" };

  // Temporarily mount system so we can copy e2fsck_static.
  bool mounted = false;
  if (android::base::GetBoolProperty("ro.build.system_root_image", false)) {
    mounted = ensure_path_mounted_at("/", "/system_root") != -1;
    partitions.push_back("/");
  } else {
    mounted = ensure_path_mounted("/system") != -1;
    partitions.push_back("/system");
  }
  if (!mounted) {
    ui->Print("Error: failed to mount system image.\n");
    return;
  }
  if (!copy_file(ui, "/system/bin/e2fsck_static", "/tmp/e2fsck.bin")) {
    ui->Print("Could not copy e2fsck to /tmp.\n");
    return;
  }
  if (umount("/system_root") < 0) {
    ui->Print("Could not unmount system image.\n");
    return;
  }

  for (const auto& partition : partitions) {
    run_e2fsck(ui, partition);
  }

  ui->Print("Finished e2fsck.\n");
}
