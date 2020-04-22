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

#include <linux/if.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

class TvDevice : public Device {
 public:
  explicit TvDevice(TvRecoveryUI* ui);
  virtual ~TvDevice();

  void PreRecovery() override;
  void PreFastboot() override;

 private:
  int SetInterfaceFlags(const unsigned set, const unsigned clr);
  void SetTitleIPv6LinkLocalAddress(const bool interface_up);

  int ctl_sock_ = -1;
  static const std::string INTERFACE;
};

const std::string TvDevice::INTERFACE = "eth0";

TvDevice::TvDevice(TvRecoveryUI* ui)
 : Device(ui) {
  ctl_sock_ = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (ctl_sock_ < 0) {
    PLOG(ERROR) << "Failed to open socket";
    return;
  }
}

TvDevice::~TvDevice() {
  if (ctl_sock_ >= 0) {
    close(ctl_sock_);
  }
}

void TvDevice::PreRecovery() {
  SetInterfaceFlags(0, IFF_UP);
  SetTitleIPv6LinkLocalAddress(false);
}

void TvDevice::PreFastboot() {
  android::base::SetProperty("fastbootd.protocol", "tcp");

  if (SetInterfaceFlags(IFF_UP, 0) < 0) {
    LOG(ERROR) << "Failed to bring up interface";
    return;
  }

  SetTitleIPv6LinkLocalAddress(true);
}

int TvDevice::SetInterfaceFlags(const unsigned set, const unsigned clr) {
  struct ifreq ifr;

  memset(&ifr, 0, sizeof(struct ifreq));
  strncpy(ifr.ifr_name, INTERFACE.c_str(), IFNAMSIZ);
  ifr.ifr_name[IFNAMSIZ - 1] = 0;

  if (ioctl(ctl_sock_, SIOCGIFFLAGS, &ifr) < 0) {
    return -1;
  }
  ifr.ifr_flags = (ifr.ifr_flags & (~clr)) | set;

  return ioctl(ctl_sock_, SIOCSIFFLAGS, &ifr);
}

void TvDevice::SetTitleIPv6LinkLocalAddress(const bool interface_up) {
  std::string ip_addr;
  FILE *fp = nullptr;

  if (interface_up && (fp = fopen("/proc/net/if_inet6", "r")) != nullptr) {
    char buffer[4096];

    while (fgets(buffer, sizeof(buffer), fp)) {
      char ipv6_addr[40];
      char iface_name[IFNAMSIZ];
      int plen, iscope;

      if (sscanf(buffer, "%32s %*08x %02x %02x %*02x %15s\n",
                 ipv6_addr, &plen, &iscope, iface_name) != 4) {
        LOG(WARNING) << "Failed to parse buffer";
        break;
      }
      if (INTERFACE == iface_name) {
        char *ptr = ipv6_addr + sizeof(ipv6_addr) - 1;

        // convert giant hex string into colon-spearated ipv6 address by
        // inserting ':' every 4 characters.
        for (int i = 32; i; i--) {
          if ((*(ptr--) = ipv6_addr[i])) {
            if (!(i & 3)) {
              *(ptr--) = ':';
            }
          }
        }
        ip_addr = ipv6_addr;
        LOG(INFO) << "Our IPv6 link-local address is " << ip_addr;
        break;
      }
    }
    fclose(fp);
  }

  (reinterpret_cast<TvRecoveryUI*>(GetUI()))->SetIPv6LinkLocalAddress(ip_addr);
}

// ----------------------------------------------------------------------------
Device* make_device() {
  return new TvDevice(new TvRecoveryUI);
}
