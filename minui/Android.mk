# Copyright (C) 2007 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

LOCAL_PATH := $(call my-dir)

# libminui (static library)
# ===============================
include $(CLEAR_VARS)

LOCAL_SRC_FILES := \
    events.cpp \
    graphics.cpp \
    graphics_adf.cpp \
    graphics_drm.cpp \
    graphics_fbdev.cpp \
    graphics_font.cpp \
    resources.cpp \

LOCAL_WHOLE_STATIC_LIBRARIES := \
    libadf \
    libdrm \
    libsync_recovery

LOCAL_STATIC_LIBRARIES := \
    libpng \
    libbase

LOCAL_CFLAGS := -Wall -Werror
LOCAL_C_INCLUDES := $(LOCAL_PATH)/include
LOCAL_EXPORT_C_INCLUDE_DIRS := $(LOCAL_PATH)/include

LOCAL_MODULE := libminui

# This used to compare against values in double-quotes (which are just
# ordinary characters in this context).  Strip double-quotes from the
# value so that either will work.

ifeq ($(subst ",,$(TARGET_RECOVERY_PIXEL_FORMAT)),ABGR_8888)
  LOCAL_CFLAGS += -DRECOVERY_ABGR
endif
ifeq ($(subst ",,$(TARGET_RECOVERY_PIXEL_FORMAT)),RGBX_8888)
  LOCAL_CFLAGS += -DRECOVERY_RGBX
endif
ifeq ($(subst ",,$(TARGET_RECOVERY_PIXEL_FORMAT)),BGRA_8888)
  LOCAL_CFLAGS += -DRECOVERY_BGRA
endif

ifneq ($(TARGET_RECOVERY_OVERSCAN_PERCENT),)
  LOCAL_CFLAGS += -DOVERSCAN_PERCENT=$(TARGET_RECOVERY_OVERSCAN_PERCENT)
else
  LOCAL_CFLAGS += -DOVERSCAN_PERCENT=0
endif

ifneq ($(TARGET_RECOVERY_DEFAULT_ROTATION),)
  LOCAL_CFLAGS += -DDEFAULT_ROTATION=$(TARGET_RECOVERY_DEFAULT_ROTATION)
else
  LOCAL_CFLAGS += -DDEFAULT_ROTATION=ROTATION_NONE
endif

include $(BUILD_STATIC_LIBRARY)

# libminui (shared library)
# ===============================
# Used by OEMs for factory test images.
include $(CLEAR_VARS)
LOCAL_MODULE := libminui
LOCAL_WHOLE_STATIC_LIBRARIES += libminui
LOCAL_SHARED_LIBRARIES := \
    libpng \
    libbase

LOCAL_CFLAGS := -Wall -Werror
LOCAL_C_INCLUDES := $(LOCAL_PATH)/include
LOCAL_EXPORT_C_INCLUDE_DIRS := $(LOCAL_PATH)/include
include $(BUILD_SHARED_LIBRARY)

# recovery_font_checker (host executable)
# ===============================
include $(CLEAR_VARS)
LOCAL_MODULE := recovery_font_checker

LOCAL_SRC_FILES := \
    graphics_font.cpp \
    recovery_font_checker.cpp \
    resources.cpp

LOCAL_SHARED_LIBRARIES := \
    libpng \
    libbase

LOCAL_CFLAGS := -Wall -Werror
LOCAL_C_INCLUDES := $(LOCAL_PATH)/include
include $(BUILD_HOST_EXECUTABLE)

# Check the recovery font only if we build the recovery image or use recovery as boot.
CHECK_FONT_IMAGE_DEP :=
ifeq (,$(filter true, $(TARGET_NO_KERNEL) $(TARGET_NO_RECOVERY)))
CHECK_FONT_IMAGE_DEP := $(PRODUCT_OUT)/recovery.img
else ifeq (true,$(BOARD_USES_RECOVERY_AS_BOOT))
CHECK_FONT_IMAGE_DEP := $(PRODUCT_OUT)/boot.img
endif

ifdef CHECK_FONT_IMAGE_DEP
checkbuild: recovery_font_test

font_checker := $(HOST_OUT_EXECUTABLES)/recovery_font_checker
font_image := $(TARGET_RECOVERY_ROOT_OUT)/res/images/font.png

.PHONY: recovery_font_test
recovery_font_test: PRIVATE_FONT_CHECKER := $(font_checker)
recovery_font_test: PRIVATE_FONT_IMAGE := $(font_image)
recovery_font_test: $(font_checker) $(CHECK_FONT_IMAGE_DEP)
	@echo Running recovery_font_test
	$(PRIVATE_FONT_CHECKER) $(PRIVATE_FONT_IMAGE)

endif # CHECK_RECOVERY_FONT_DEP
