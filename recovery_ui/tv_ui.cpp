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

#include "recovery_ui/tv_ui.h"

#include <arpa/inet.h>
#include <netutils/ifc.h>

static constexpr const char* eth0 = "eth0";

void TVRecoveryUI::SetTitle(const std::vector<std::string>& lines) {
  title_lines_ = lines;

  // Append IP address if have
  if (ifc_init() == 0) {
    in_addr_t addr;
    if (ifc_get_addr(eth0, &addr) == 0) {
      if (addr != 0) {
        struct in_addr in_addr;
        in_addr.s_addr = addr;
        std::string str_addr = inet_ntoa(in_addr);
        title_lines_.push_back("IP Address - " + str_addr);
      }
    }
  }
  ifc_close();
}
