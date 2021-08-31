/*
 * Copyright (C) 2021 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at:
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

#include <android/dlext.h>
#include <fuzzer/FuzzedDataProvider.h>
#include "install/include/install/install.h"
#include "otautil/boot_state.h"
#include "recovery.h"
#include "recovery_ui/ui.h"
#include "recovery_utils/roots.h"

constexpr uint16_t kRandomStringLength = 256;
constexpr const char* kTempPath = "/data/local/tmp";

// No. of entries in g_menu_actions in bootable/recovery/recovery_ui/device.cpp
constexpr uint8_t kMaxPosition = 13;

extern "C" {
android_namespace_t* android_get_exported_namespace(const char*) {
  return nullptr;
}
}

enum ARG_TYPE_T { ARG_NONE, ARG_UINT8, ARG_STRING };

struct arguments {
  std::string key;
  ARG_TYPE_T type;
};

struct arguments kArguments[] = {
  /* Argument(s) which do not require any value*/
  { "--rescue", ARG_NONE },
  { "--wipe_ab", ARG_NONE },
  { "--fastboot", ARG_NONE },
  { "--security", ARG_NONE },
  { "--sideload", ARG_NONE },
  { "--just_exit", ARG_NONE },
  { "--show_text", ARG_NONE },
  { "--wipe_data", ARG_NONE },
  { "--wipe_cache", ARG_NONE },
  { "--shutdown_after", ARG_NONE },
  { "--install_with_fuse", ARG_NONE },
  { "--prompt_and_wipe_data", ARG_NONE },
  { "--sideload_auto_reboot", ARG_NONE },

  /* Argument(s) which require value of type uint8_t */
  { "--retry_count", ARG_UINT8 },
  { "--wipe_package_size", ARG_UINT8 },

  /* Argument(s) which require value of type std::string */
  { "--locale", ARG_STRING },
  { "--reason", ARG_STRING },
  { "--update_package", ARG_STRING },
};

class FuzzerRecoveryUI : public RecoveryUI {
 public:
  FuzzerRecoveryUI(FuzzedDataProvider* fdp) {
    mFdp = fdp;
  }

  void SetBackground(Icon /* icon */) {}

  void SetSystemUpdateText(bool /* securityUpdate */) {}

  void SetProgressType(ProgressType /* type */) {}

  void ShowProgress(float /* portion */, float /* seconds */) {}

  void SetProgress(float /* fraction */) {}

  void SetStage(int32_t /* current */, int32_t /* max */) {}

  void ShowText(bool /* visible */) {}

  void SetTitle(const std::vector<std::string>& /* lines */) {}

  void Print(const char* /* fmt */, ...) {}

  void PrintOnScreenOnly(const char* /* fmt */, ...) {}

  void ShowFile(const std::string& /* filename */) {}

  std::string GetLocale() const {
    return mFdp->PickValueInArray<std::string>(
        { DEFAULT_LOCALE, mFdp->ConsumeRandomLengthString(kRandomStringLength) });
  }

  bool IsTextVisible() {
    return mFdp->ConsumeBool();
  }

  bool WasTextEverVisible() {
    return mFdp->ConsumeBool();
  }

  size_t ShowMenuFuzzedVal() {
    if (mFdp->remaining_bytes() == 0) {
      return static_cast<size_t>(RecoveryUI::KeyError::INTERRUPTED);
    }
    return (mFdp->ConsumeBool()) ? mFdp->ConsumeIntegralInRange<size_t>(0, kMaxPosition)
                                 : static_cast<size_t>(RecoveryUI::KeyError::TIMED_OUT);
  }

  size_t ShowMenu(const std::vector<std::string>& /* headers */,
                  const std::vector<std::string>& /* items */, size_t /* initialSelection */,
                  bool /* menuOnly */,
                  const std::function<int32_t(int32_t, bool)>& /* keyHandler */) {
    return ShowMenuFuzzedVal();
  }

  size_t ShowPromptWipeDataMenu(const std::vector<std::string>& /* backupHeaders */,
                                const std::vector<std::string>& /* backupItems */,
                                const std::function<int32_t(int32_t, bool)>& /* keyHandle */) {
    return ShowMenuFuzzedVal();
  }

  size_t ShowPromptWipeDataConfirmationMenu(
      const std::vector<std::string>& /* backupHeaders */,
      const std::vector<std::string>& /* backupItems */,
      const std::function<int32_t(int32_t, bool)>& /* keyHandle */) {
    return ShowMenuFuzzedVal();
  }

 private:
  FuzzedDataProvider* mFdp = nullptr;
};

InstallResult ApplyFromAdb(Device* /* device */, bool /* rescueMode */,
                           Device::BuiltinAction* /* rebootAction */) {
  return INSTALL_SUCCESS;
}

extern "C" int32_t LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  load_volume_table();
  FuzzedDataProvider fdp(data, size);

  std::vector<std::string> args;
  args.push_back("recovery_fuzzer");
  for (struct arguments arg : kArguments) {
    if (!fdp.ConsumeBool()) {
      // Skip this argument
      continue;
    }

    std::string val;
    switch (arg.type) {
      case ARG_UINT8: {
        val = "=" + std::to_string(fdp.ConsumeIntegral<uint8_t>());
        break;
      }
      case ARG_STRING: {
        val = "=" + fdp.PickValueInArray<std::string>(
                        { DEFAULT_LOCALE, "update_in_progress", "reboot", kTempPath,
                          fdp.ConsumeRandomLengthString(kRandomStringLength) });
        break;
      }
      default: {
        break;
      }
    }
    args.push_back(arg.key + val);
  }

  FuzzerRecoveryUI* ui = new FuzzerRecoveryUI(&fdp);
  Device* device = new Device(ui);

  std::string reason = fdp.PickValueInArray<std::string>(
      { "update_in_progress", "reboot", fdp.ConsumeRandomLengthString(kRandomStringLength) });
  std::string stage = fdp.PickValueInArray<std::string>(
      { "stage", fdp.ConsumeRandomLengthString(kRandomStringLength) });
  BootState bootState(reason, stage);
  device->SetBootState(&bootState);

  start_recovery(device, args);

  delete (device);
  device = nullptr;
  return 0;
}
