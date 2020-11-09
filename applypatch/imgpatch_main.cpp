#include <string>

#include <android-base/file.h>
#include <android-base/logging.h>

#include "applypatch/imgpatch.h"

int main(int argc, char** argv) {
  CHECK(argc == 4);

  std::string patched;
  std::string source;
  std::string patch;

  CHECK(android::base::ReadFileToString(argv[1], &source));
  CHECK(android::base::ReadFileToString(argv[2], &patch));

  CHECK_EQ(0, ApplyImagePatch(reinterpret_cast<const unsigned char*>(source.data()), source.size(),
                              reinterpret_cast<const unsigned char*>(patch.data()), patch.size(),
                              [&](const unsigned char* data, size_t len) {
                                patched.append(reinterpret_cast<const char*>(data), len);
                                return len;
                              }));

  CHECK(android::base::WriteStringToFile(patched, argv[3]));
}