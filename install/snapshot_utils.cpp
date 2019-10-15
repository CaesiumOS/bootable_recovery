
/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include <libsnapshot/snapshot.h>

#include "recovery_ui/device.h"
#include "recovery_ui/ui.h"
#include "recovery_utils/roots.h"

using android::snapshot::SnapshotManager;

static bool DoPendingMerge(Device* device) {
  RecoveryUI* ui = device->GetUI();
  auto sm = SnapshotManager::NewForFirstStageMount();
  if (!sm) {
    ui->Print("Could not create SnapshotManager.\n");
    return false;
  }

  auto callback = [&]() -> void {
    double progress;
    sm->GetUpdateState(&progress);
    ui->Print("Waiting for merge to complete: %.2f\n", progress);
  };
  if (!sm->HandleImminentDataWipe(callback)) {
    ui->Print("Unable to complete update merge.\n");
    return false;
  }
  return true;
}

bool FinishPendingSnapshotMerges(Device* device) {
  RecoveryUI* ui = device->GetUI();

  load_volume_table();
  if (!volume_for_mount_point("/metadata")) {
    // No /metadata implies no Virtual A/B.
    return true;
  }
  if (ensure_path_mounted("/metadata") != 0) {
    ui->Print("Unable to mount /metadata\n");
    return false;
  }

  bool ok = DoPendingMerge(device);
  ensure_path_unmounted("/metadata");

  return ok;
}
