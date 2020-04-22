/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "recovery_ui/device.h"
#include "recovery_ui/tv_ui.h"

#include <android-base/logging.h>
#include <android-base/properties.h>

#include <arpa/inet.h>
#include <netutils/ifc.h>

extern "C" {
extern int do_dhcp(char*);
};

static constexpr const char* eth0 = "eth0";

class TVDevice : public Device {
 public:
  explicit TVDevice(RecoveryUI* ui) : Device(ui) {}
  virtual ~TVDevice() {}

  virtual void PreRecovery() {
    ifc_disable(eth0);
  }

  virtual void PreFastboot() {
    android::base::SetProperty("sys.fastbootd.protocol", "tcp");
    if (ifc_init() == 0) {
      if (do_dhcp(const_cast<char*>(eth0))) {
        LOG(ERROR) << "Failed to get eth0 IP address";
      }
    } else {
      LOG(ERROR) << "Failed to ifc_init";
    }
    ifc_close();
  }
};

Device* make_device() {
  return new TVDevice(new TVRecoveryUI);
}
