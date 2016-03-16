/*
 * Copyright (C) 2016 The Android Open Source Project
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

// A simple executable that wraps ApplyImagePatch.
// It is used by paycheck.py in Chrome OS.

#include <err.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <vector>

#include "applypatch/imgpatch.h"

using std::vector;

static void ReadFileToVector(const char* filename, vector<uint8_t>* data) {
    struct stat sb;
    if (stat(filename, &sb) != 0)
        err(2, "failed to stat %s", filename);
    data->resize(sb.st_size);
    FILE *fin = fopen(filename, "rb");
    if (fin == nullptr)
        err(2, "failed to fopen %s", filename);
    if (fread(data->data(), data->size(), 1, fin) != 1)
        err(2, "failed to fread %s", filename);
    fclose(fin);
}

static ssize_t Sink(const unsigned char* data, ssize_t len, void* token) {
    FILE* fout = reinterpret_cast<FILE*>(token);
    return fwrite(data, 1, len, fout);
}

int main(int argc, char** argv) {
    if (argc != 4)
        errx(1, "usage: %s <src-file> <tgt-file> <patch-file>", argv[0]);

    vector<uint8_t> src, patch;
    ReadFileToVector(argv[1], &src);
    ReadFileToVector(argv[3], &patch);

    FILE* fout = fopen(argv[2], "wb");
    if (fout == nullptr)
        err(2, "failed to fopen %s", argv[2]);

    int result = ApplyImagePatch(src.data(), src.size(), patch.data(),
                                 patch.size(), Sink, fout);
    fclose(fout);
    return result;
}
