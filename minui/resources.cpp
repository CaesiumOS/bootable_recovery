/*
 * Copyright (C) 2007 The Android Open Source Project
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

#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

#include <regex>
#include <string>
#include <vector>

#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <png.h>

#include "minui/minui.h"

#define SURFACE_DATA_ALIGNMENT 8

static GRSurface* malloc_surface(size_t data_size) {
    size_t size = sizeof(GRSurface) + data_size + SURFACE_DATA_ALIGNMENT;
    unsigned char* temp = static_cast<unsigned char*>(malloc(size));
    if (temp == NULL) return NULL;
    GRSurface* surface = reinterpret_cast<GRSurface*>(temp);
    surface->data = temp + sizeof(GRSurface) +
        (SURFACE_DATA_ALIGNMENT - (sizeof(GRSurface) % SURFACE_DATA_ALIGNMENT));
    return surface;
}

// Class to handle the png file parsing. It also holds the ownership of the png pointer and the
// opened file pointer. Both will be destroyed/closed when this object goes out of scope.
class PngReader {
 public:
  PngReader() = default;

  ~PngReader();

  png_uint_32 GetWidth() const {
    return width_;
  }

  png_uint_32 GetHeight() const {
    return height_;
  }

  png_byte GetChannels() const {
    return channels_;
  }

  png_structp GetPngPtr() {
    return png_ptr_;
  }

  png_infop GetInfoPtr() {
    return info_ptr_;
  }

  int Initialize(const std::string& name);

 private:
  png_structp png_ptr_{ nullptr };
  png_infop info_ptr_{ nullptr };
  png_uint_32 width_;
  png_uint_32 height_;
  png_byte channels_;

  // After initialization, We'll keep the file pointer open before destruction of PngReader.
  FILE* png_fp_{ nullptr };
};

PngReader::~PngReader() {
  if (png_ptr_) {
    png_destroy_read_struct(&png_ptr_, &info_ptr_, nullptr);
  }
  if (png_fp_) {
    fclose(png_fp_);
  }
}

int PngReader::Initialize(const std::string& name) {
  unsigned char header[8];
  int color_type, bit_depth;
  size_t bytesRead;

  std::string resPath = android::base::StringPrintf("/res/images/%s.png", name.c_str());
  png_fp_ = fopen(resPath.c_str(), "rbe");
  if (!png_fp_) {
    return -1;
  }

  bytesRead = fread(header, 1, sizeof(header), png_fp_);
  if (bytesRead != sizeof(header)) {
    return -2;
  }

  if (png_sig_cmp(header, 0, sizeof(header))) {
    return -3;
  }

  png_ptr_ = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  if (!png_ptr_) {
    return -4;
  }

  info_ptr_ = png_create_info_struct(png_ptr_);
  if (!info_ptr_) {
    return -5;
  }

  if (setjmp(png_jmpbuf(png_ptr_))) {
    return -6;
  }

  png_init_io(png_ptr_, png_fp_);
  png_set_sig_bytes(png_ptr_, sizeof(header));
  png_read_info(png_ptr_, info_ptr_);

  png_get_IHDR(png_ptr_, info_ptr_, &width_, &height_, &bit_depth, &color_type, nullptr, nullptr,
               nullptr);

  channels_ = png_get_channels(png_ptr_, info_ptr_);

  if (bit_depth == 8 && channels_ == 3 && color_type == PNG_COLOR_TYPE_RGB) {
    // 8-bit RGB images: great, nothing to do.
  } else if (bit_depth <= 8 && channels_ == 1 && color_type == PNG_COLOR_TYPE_GRAY) {
    // 1-, 2-, 4-, or 8-bit gray images: expand to 8-bit gray.
    png_set_expand_gray_1_2_4_to_8(png_ptr_);
  } else if (bit_depth <= 8 && channels_ == 1 && color_type == PNG_COLOR_TYPE_PALETTE) {
    // paletted images: expand to 8-bit RGB.  Note that we DON'T
    // currently expand the tRNS chunk (if any) to an alpha
    // channel, because minui doesn't support alpha channels in
    // general.
    png_set_palette_to_rgb(png_ptr_);
    channels_ = 3;
  } else {
    fprintf(stderr, "minui doesn't support PNG depth %d channels %d color_type %d\n", bit_depth,
            channels_, color_type);
    return -7;
  }

  return 0;
}

// "display" surfaces are transformed into the framebuffer's required
// pixel format (currently only RGBX is supported) at load time, so
// gr_blit() can be nothing more than a memcpy() for each row.  The
// next two functions are the only ones that know anything about the
// framebuffer pixel format; they need to be modified if the
// framebuffer format changes (but nothing else should).

// Allocate and return a GRSurface* sufficient for storing an image of
// the indicated size in the framebuffer pixel format.
static GRSurface* init_display_surface(png_uint_32 width, png_uint_32 height) {
    GRSurface* surface = malloc_surface(width * height * 4);
    if (surface == NULL) return NULL;

    surface->width = width;
    surface->height = height;
    surface->row_bytes = width * 4;
    surface->pixel_bytes = 4;

    return surface;
}

// Copy 'input_row' to 'output_row', transforming it to the
// framebuffer pixel format.  The input format depends on the value of
// 'channels':
//
//   1 - input is 8-bit grayscale
//   3 - input is 24-bit RGB
//   4 - input is 32-bit RGBA/RGBX
//
// 'width' is the number of pixels in the row.
static void transform_rgb_to_draw(unsigned char* input_row,
                                  unsigned char* output_row,
                                  int channels, int width) {
    int x;
    unsigned char* ip = input_row;
    unsigned char* op = output_row;

    switch (channels) {
        case 1:
            // expand gray level to RGBX
            for (x = 0; x < width; ++x) {
                *op++ = *ip;
                *op++ = *ip;
                *op++ = *ip;
                *op++ = 0xff;
                ip++;
            }
            break;

        case 3:
            // expand RGBA to RGBX
            for (x = 0; x < width; ++x) {
                *op++ = *ip++;
                *op++ = *ip++;
                *op++ = *ip++;
                *op++ = 0xff;
            }
            break;

        case 4:
            // copy RGBA to RGBX
            memcpy(output_row, input_row, width*4);
            break;
    }
}

int res_create_display_surface(const char* name, GRSurface** pSurface) {
  *pSurface = nullptr;

  PngReader png_reader;
  int result = png_reader.Initialize(name);
  if (result < 0) return result;

  png_structp png_ptr = png_reader.GetPngPtr();
  png_uint_32 width = png_reader.GetWidth();
  png_uint_32 height = png_reader.GetHeight();

  GRSurface* surface = init_display_surface(width, height);
  if (!surface) {
    return -8;
    }

#if defined(RECOVERY_ABGR) || defined(RECOVERY_BGRA)
    png_set_bgr(png_ptr);
#endif

    for (unsigned int y = 0; y < height; ++y) {
      std::vector<unsigned char> p_row(width * 4);
      png_read_row(png_ptr, p_row.data(), nullptr);
      transform_rgb_to_draw(p_row.data(), surface->data + y * surface->row_bytes,
                            png_reader.GetChannels(), width);
    }

    *pSurface = surface;

    return 0;
}

int res_create_multi_display_surface(const char* name, int* frames, int* fps,
        GRSurface*** pSurface) {
  *pSurface = nullptr;
  *frames = -1;

  PngReader png_reader;
  int result = png_reader.Initialize(name);
  if (result < 0) return result;

  png_structp png_ptr = png_reader.GetPngPtr();
  png_uint_32 width = png_reader.GetWidth();
  png_uint_32 height = png_reader.GetHeight();
  *frames = 1;
  *fps = 20;
  png_textp text;
  int num_text;
  if (png_get_text(png_ptr, png_reader.GetInfoPtr(), &text, &num_text)) {
    for (int i = 0; i < num_text; ++i) {
      if (text[i].key && strcmp(text[i].key, "Frames") == 0 && text[i].text) {
        *frames = atoi(text[i].text);
      } else if (text[i].key && strcmp(text[i].key, "FPS") == 0 && text[i].text) {
        *fps = atoi(text[i].text);
      }
    }
    printf("  found frames = %d\n", *frames);
    printf("  found fps = %d\n", *fps);
    }

    if (*frames <= 0 || *fps <= 0) {
        printf("bad number of frames (%d) and/or FPS (%d)\n", *frames, *fps);
        result = -10;
        goto exit;
    }

    if (height % *frames != 0) {
        printf("bad height (%d) for frame count (%d)\n", height, *frames);
        result = -9;
        goto exit;
    }

    GRSurface** surface = static_cast<GRSurface**>(calloc(*frames, sizeof(GRSurface*)));
    if (!surface) {
      result = -8;
      goto exit;
    }
    for (int i = 0; i < *frames; ++i) {
        surface[i] = init_display_surface(width, height / *frames);
        if (surface[i] == nullptr) {
          result = -8;
          goto exit;
        }
    }

#if defined(RECOVERY_ABGR) || defined(RECOVERY_BGRA)
    png_set_bgr(png_reader.png_ptr);
#endif

    for (unsigned int y = 0; y < height; ++y) {
      std::vector<unsigned char> p_row(width * 4);
      png_read_row(png_ptr, p_row.data(), nullptr);
      int frame = y % *frames;
      unsigned char* out_row = surface[frame]->data + (y / *frames) * surface[frame]->row_bytes;
      transform_rgb_to_draw(p_row.data(), out_row, png_reader.GetChannels(), width);
    }

    *pSurface = surface;

exit:
    if (result < 0) {
        if (surface) {
            for (int i = 0; i < *frames; ++i) {
                free(surface[i]);
            }
            free(surface);
        }
    }
    return result;
}

int res_create_alpha_surface(const char* name, GRSurface** pSurface) {
  *pSurface = nullptr;

  PngReader png_reader;
  int result = png_reader.Initialize(name);
  if (result < 0) return result;

  if (png_reader.GetChannels() != 1) {
    return -7;
    }

    png_structp png_ptr = png_reader.GetPngPtr();
    png_uint_32 width = png_reader.GetWidth();
    png_uint_32 height = png_reader.GetHeight();
    GRSurface* surface = malloc_surface(width * height);
    if (!surface) {
      return -8;
    }
    surface->width = width;
    surface->height = height;
    surface->row_bytes = width;
    surface->pixel_bytes = 1;

#if defined(RECOVERY_ABGR) || defined(RECOVERY_BGRA)
    png_set_bgr(png_ptr);
#endif

    for (unsigned int y = 0; y < height; ++y) {
      unsigned char* p_row = surface->data + y * surface->row_bytes;
      png_read_row(png_ptr, p_row, nullptr);
    }

    *pSurface = surface;

    return 0;
}

// This function tests if a locale string stored in PNG (prefix) matches
// the locale string provided by the system (locale).
bool matches_locale(const std::string& prefix, const std::string& locale) {
  // According to the BCP 47 format, A locale string may consists of:
  // language-{extlang}-{script}-{region}-{variant}
  // The locale headers in PNG mostly consist of language-{region} except for sr-Latn, and some
  // android's system locale can have the format language-{script}-{region}.

  // Return true if the whole string of prefix matches the top part of locale. Otherwise try to
  // match the locale string without the {script} section.
  // For instance, prefix == "en" matches locale == "en-US", prefix == "sr-Latn" matches locale
  // == "sr-Latn-BA", and prefix == "zh-CN" matches locale == "zh-Hans-CN".
  if (android::base::StartsWith(locale, prefix.c_str())) {
    return true;
  }

  size_t separator = prefix.find('-');
  if (separator == std::string::npos) {
    return false;
  }
  std::regex loc_regex(prefix.substr(0, separator) + "-[A-Za-z]*" + prefix.substr(separator));
  return std::regex_match(locale, loc_regex);
}

std::vector<std::string> get_locales_in_png(const std::string& png_name) {
  PngReader png_reader;
  int status = png_reader.Initialize(png_name.c_str());
  if (status < 0) {
    printf("Failed to open %s\n", png_name.c_str());
    return {};
  }
  if (png_reader.GetChannels() != 1) {
    printf("Expect input png to have 1 data channel, this file has %d\n", png_reader.GetChannels());
    return {};
  }

  std::vector<std::string> result;
  std::vector<unsigned char> row(png_reader.GetWidth());
  for (png_uint_32 y = 0; y < png_reader.GetHeight(); ++y) {
    png_read_row(png_reader.GetPngPtr(), row.data(), nullptr);
    int h = (row[3] << 8) | row[2];
    std::string loc(reinterpret_cast<char*>(&row[5]));
    if (!loc.empty()) {
      result.push_back(loc);
    }
    for (int i = 0; i < h; ++i, ++y) {
      png_read_row(png_reader.GetPngPtr(), row.data(), nullptr);
    }
  }

  return result;
}

int res_create_localized_alpha_surface(const char* name,
                                       const char* locale,
                                       GRSurface** pSurface) {
  *pSurface = nullptr;
  if (locale == nullptr) {
    return 0;
    }

    PngReader png_reader;
    int result = png_reader.Initialize(name);
    if (result < 0) return result;

    if (png_reader.GetChannels() != 1) {
      return -7;
    }

    png_structp png_ptr = png_reader.GetPngPtr();
    png_uint_32 width = png_reader.GetWidth();
    png_uint_32 height = png_reader.GetHeight();
    for (unsigned int y = 0; y < height; ++y) {
      std::vector<unsigned char> row(width);
      png_read_row(png_ptr, row.data(), nullptr);
      int w = (row[1] << 8) | row[0];
      int h = (row[3] << 8) | row[2];
      __unused int len = row[4];
      char* loc = reinterpret_cast<char*>(&row[5]);

      if (y + 1 + h >= height || matches_locale(loc, locale)) {
        printf("  %20s: %s (%d x %d @ %d)\n", name, loc, w, h, y);

        GRSurface* surface = malloc_surface(w * h);
        if (!surface) {
          return -8;
        }
        surface->width = w;
        surface->height = h;
        surface->row_bytes = w;
        surface->pixel_bytes = 1;

        int i;
        for (i = 0; i < h; ++i, ++y) {
          png_read_row(png_ptr, row.data(), nullptr);
          memcpy(surface->data + i * w, row.data(), w);
        }

        *pSurface = surface;
        break;
      } else {
        for (int i = 0; i < h; ++i, ++y) {
          png_read_row(png_ptr, row.data(), nullptr);
        }
      }
    }

    return 0;
}

void res_free_surface(GRSurface* surface) {
    free(surface);
}
