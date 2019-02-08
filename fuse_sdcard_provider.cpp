/*
 * Copyright (C) 2014 The Android Open Source Project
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

#include "fuse_sdcard_provider.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <functional>

#include <android-base/file.h>
#include <android-base/logging.h>

#include "fuse_sideload.h"
#include "install.h"

struct file_data {
  int fd;  // the underlying sdcard file

  uint64_t file_size;
  uint32_t block_size;
};

static int read_block_file(const file_data& fd, uint32_t block, uint8_t* buffer,
                           uint32_t fetch_size) {
  off64_t offset = static_cast<off64_t>(block) * fd.block_size;
  if (TEMP_FAILURE_RETRY(lseek64(fd.fd, offset, SEEK_SET)) == -1) {
    fprintf(stderr, "seek on sdcard failed: %s\n", strerror(errno));
    return -EIO;
  }

  if (!android::base::ReadFully(fd.fd, buffer, fetch_size)) {
    fprintf(stderr, "read on sdcard failed: %s\n", strerror(errno));
    return -EIO;
  }

  return 0;
}

bool start_sdcard_fuse(const std::string& path, const std::string& mount_point) {
  struct stat sb;
  if (stat(path.c_str(), &sb) == -1) {
    fprintf(stderr, "failed to stat %s: %s\n", path.c_str(), strerror(errno));
    return false;
  }

  file_data fd;
  fd.fd = open(path.c_str(), O_RDONLY);
  if (fd.fd == -1) {
    fprintf(stderr, "failed to open %s: %s\n", path.c_str(), strerror(errno));
    return false;
  }
  fd.file_size = sb.st_size;
  fd.block_size = 65536;

  provider_vtab vtab;
  vtab.read_block = std::bind(&read_block_file, fd, std::placeholders::_1, std::placeholders::_2,
                              std::placeholders::_3);
  vtab.close = [&fd]() { close(fd.fd); };

  // The installation process expects to find the sdcard unmounted. Unmount it with MNT_DETACH so
  // that our open file continues to work but new references see it as unmounted.
  umount2("/sdcard", MNT_DETACH);

  return run_fuse_sideload(vtab, fd.file_size, fd.block_size, mount_point.c_str()) == 0;
}

int StartFuseAndInstallPackage(
    const std::string& file_path, const std::string& mount_point, int time_out,
    const std::function<bool(const std::string&, const std::string&)>& fuse_starter,
    const std::function<int(const std::string&)>& install_function) {
  // We used to use fuse in a thread as opposed to a process. Since accessing
  // through fuse involves going from kernel to userspace to kernel, it leads
  // to deadlock when a page fault occurs. (Bug: 26313124)
  pid_t child;
  if ((child = fork()) == 0) {
    bool status = fuse_starter(file_path, mount_point);

    _exit(status ? EXIT_SUCCESS : EXIT_FAILURE);
  }

  int status;
  auto tear_down = [child, &status, &mount_point](bool waited) {
    if (!waited) {
      // Calling stat() on this magic filename signals the fuse
      // filesystem to shut down.
      std::string exit_pathname = mount_point + "/" + FUSE_SIDELOAD_HOST_EXIT_FLAG;
      struct stat sb;
      stat(exit_pathname.c_str(), &sb);

      waitpid(child, &status, 0);
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
      LOG(ERROR) << "Error exit from the fuse process: " << WEXITSTATUS(status);
    }
  };

  for (int i = 0; i < time_out; ++i) {
    if (waitpid(child, &status, WNOHANG) == -1) {
      LOG(ERROR) << "Failed to start subprocess";
      tear_down(true);
      return INSTALL_ERROR;
    }

    std::string fuse_pathname = mount_point + "/" + FUSE_SIDELOAD_HOST_FILENAME;
    struct stat sb;
    if (stat(fuse_pathname.c_str(), &sb) != -1) {
      // The mounted path is ready to use.
      break;
    }

    if (errno == ENOENT && i < time_out - 1) {
      sleep(1);
      continue;
    } else {
      PLOG(ERROR) << "Timed out waiting for the fuse-provided package.";
      kill(child, SIGKILL);
      tear_down(false);
      return INSTALL_ERROR;
    }
  }

  int result = install_function(mount_point);
  tear_down(false);

  return result;
}
