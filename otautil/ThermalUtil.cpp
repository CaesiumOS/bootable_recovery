//
// Created by xunchang on 3/14/17.
//

#include "ThermalUtil.h"

#include <dirent.h>
#include <stdio.h>

#include <string>
#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
static constexpr auto THERMAL_PREFIX = "/sys/class/thermal/";

static int thermal_filter(const dirent* de) {
  if (android::base::StartsWith(de->d_name, "thermal_zone")) {
      return 1;
  }
  return 0;
}

int GetMaxCpuTemperature() {
  dirent** namelist;
  int n = scandir(THERMAL_PREFIX, &namelist, thermal_filter, alphasort);
  if (n == -1) {
    PLOG(ERROR) << "Failed to scan dir " << THERMAL_PREFIX;
    return -1;
  }
  if (n == 0) {
    LOG(ERROR) << "Failed to find CPU thermal info in " << THERMAL_PREFIX;
    return -1;
  }

  int max_temperature = -1;
  while (n--) {
    std::string path = THERMAL_PREFIX + std::string(namelist[n]->d_name) + "/temp";

    std::string content;
    if (!android::base::ReadFileToString(path, &content)) {
      PLOG(ERROR) << "Failed to read " << path;
      continue;
    }
    int temperature;
    if (!android::base::ParseInt(android::base::Trim(content), &temperature)) {
      LOG(ERROR) << "Failed to parse integer in " << content;
      continue;
    }

    LOG(INFO) << path << " : " << temperature;
    max_temperature = (temperature > max_temperature) ? temperature : max_temperature;
    free(namelist[n]);
  }
  free(namelist);
  return max_temperature;
}