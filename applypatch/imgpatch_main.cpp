#include "applypatch/imgpatch.h"

#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/types.h>
#include <unistd.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
#include <openssl/sha.h>

int main(int argc, char** argv) {
  if (argc < 2) {
    printf("usage: <src-file> <tgt-file> <patch>");
    return 2;
  }

  std::string memory_sink_str;  // Don't need to reserve space.
  SinkFn sink = [&memory_sink_str](const unsigned char* data, size_t len) {
    memory_sink_str.append(reinterpret_cast<const char*>(data), len);
    return len;
  };

  std::string src_data;
  android::base::ReadFileToString(argv[1], &src_data);

  std::string patch_data;
  android::base::ReadFileToString(argv[3], &patch_data);

  ApplyImagePatch(reinterpret_cast<const uint8_t*>(src_data.data()), src_data.size(),
                  reinterpret_cast<const uint8_t*>(patch_data.data()), patch_data.size(), sink);

  android::base::WriteStringToFile(memory_sink_str, argv[2]);
  return 0;
}
