/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "updater/dynamic_partitions.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <fs_mgr.h>
#include <fs_mgr_dm_linear.h>
#include <libdm/dm.h>
#include <liblp/builder.h>

#include "edify/expr.h"
#include "otautil/error_code.h"

using android::base::ParseUint;
using android::dm::DeviceMapper;
using android::dm::DmDeviceState;
using android::fs_mgr::CreateLogicalPartition;
using android::fs_mgr::DestroyLogicalPartition;
using android::fs_mgr::LpMetadata;
using android::fs_mgr::MetadataBuilder;
using android::fs_mgr::PartitionOpener;

static constexpr std::chrono::milliseconds kMapTimeout{ 1000 };

static std::string GetSuperDevice() {
  return "/dev/block/by-name/" + fs_mgr_get_super_partition_name();
}

// A wrapper class around MetadataBuilder.
class MetadataBuilderWrapper {
 public:
  MetadataBuilderWrapper() {
    builder_ = MetadataBuilder::New(PartitionOpener(), GetSuperDevice(), 0);
    if (builder_ == nullptr) {
      LOG(ERROR) << "Failed to load dynamic partition metadata.";
    }
  }

  MetadataBuilder* operator->() const {
    return builder_.get();
  }

  operator bool() const {
    return builder_ != nullptr;
  }

  Value* Store() {
    return StoreMetadata() ? StringValue("t") : StringValue("");
  }

 private:
  bool StoreMetadata() {
    auto metadata = builder_->Export();
    builder_ = nullptr;
    if (metadata == nullptr) {
      LOG(ERROR) << "Failed to export metadata.";
      return false;
    }
    if (!UpdatePartitionTable(GetSuperDevice(), *metadata, 0)) {
      LOG(ERROR) << "Failed to write metadata.";
      return false;
    }
    return true;
  }
  std::unique_ptr<MetadataBuilder> builder_;
};

static std::vector<std::string> ReadStringArgs(const char* name, State* state,
                                               const std::vector<std::unique_ptr<Expr>>& argv,
                                               const std::vector<std::string>& arg_names) {
  if (argv.size() != arg_names.size()) {
    ErrorAbort(state, kArgsParsingFailure, "%s expects %zu arguments, got %zu", name,
               arg_names.size(), argv.size());
    return {};
  }

  std::vector<std::unique_ptr<Value>> args;
  if (!ReadValueArgs(state, argv, &args)) {
    return {};
  }

  CHECK_EQ(args.size(), arg_names.size());

  for (size_t i = 0; i < arg_names.size(); ++i) {
    if (args[i]->type != Value::Type::STRING) {
      ErrorAbort(state, kArgsParsingFailure, "%s argument to %s must be string",
                 arg_names[i].c_str(), name);
      return {};
    }
  }

  std::vector<std::string> ret;
  std::transform(args.begin(), args.end(), std::back_inserter(ret),
                 [](const auto& arg) { return arg->data; });
  return ret;
}

static bool UnmapPartitionOnDeviceMapper(const std::string& partition_name) {
  auto state = DeviceMapper::Instance().GetState(partition_name);
  if (state == DmDeviceState::INVALID) {
    return true;
  }
  if (state == DmDeviceState::ACTIVE) {
    return DestroyLogicalPartition(partition_name, kMapTimeout);
  }
  LOG(ERROR) << "Unknown device mapper state: "
             << static_cast<std::underlying_type_t<DmDeviceState>>(state);
  return false;
}

static bool MapPartitionOnDeviceMapper(const std::string& partition_name, std::string* path) {
  auto state = DeviceMapper::Instance().GetState(partition_name);
  if (state == DmDeviceState::INVALID) {
    return CreateLogicalPartition(GetSuperDevice(), 0 /* metadata slot */, partition_name,
                                  true /* force writable */, kMapTimeout, path);
  }

  if (state == DmDeviceState::ACTIVE) {
    return DeviceMapper::Instance().GetDmDevicePathByName(partition_name, path);
  }
  LOG(ERROR) << "Unknown device mapper state: "
             << static_cast<std::underlying_type_t<DmDeviceState>>(state);
  return false;
}

Value* UnmapPartitionFn(const char* name, State* state,
                        const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "name" });
  if (args.empty()) return StringValue("");

  return UnmapPartitionOnDeviceMapper(args[0]) ? StringValue("t") : StringValue("");
}

Value* MapPartitionFn(const char* name, State* state,
                      const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "name" });
  if (args.empty()) return StringValue("");

  std::string path;
  bool result = MapPartitionOnDeviceMapper(args[0], &path);
  return result ? StringValue(path) : StringValue("");
}

Value* ResizePartitionFn(const char* name, State* state,
                         const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "name", "size" });
  if (args.empty()) return StringValue("");

  const auto& partition_name = args[0];
  uint64_t size;
  if (!ParseUint(args[1], &size)) {
    ErrorAbort(state, kArgsParsingFailure,
               "size argument to resize_partition must be uint64, but is %s", args[1].c_str());
    return StringValue("");
  }

  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");

  auto partition = builder->FindPartition(partition_name);
  if (partition == nullptr) {
    LOG(ERROR) << "Failed to find partition " << partition_name
               << " in dynamic partition metadata.";
    return StringValue("");
  }
  if (!builder->ResizePartition(partition, size)) {
    LOG(ERROR) << "Failed to resize partition " << partition_name << " to size " << size << ".";
    return StringValue("");
  }

  return builder.Store();
}

Value* RemovePartitionFn(const char* name, State* state,
                         const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "name" });
  if (args.empty()) return StringValue("");

  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");

  builder->RemovePartition(args[0]);

  return builder.Store();
}

Value* AddPartitionFn(const char* name, State* state,
                      const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "name", "group_name" });
  if (args.empty()) return StringValue("");
  const auto& partition_name = args[0];
  const auto& group_name = args[1];

  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");

  if (builder->AddPartition(partition_name, group_name, LP_PARTITION_ATTR_READONLY) == nullptr) {
    LOG(ERROR) << "Failed to add partition " << partition_name << " to group " << group_name << ".";
    return StringValue("");
  }

  return builder.Store();
}

Value* MovePartitionFn(const char* name, State* state,
                       const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "name", "group_name" });
  if (args.empty()) return StringValue("");
  const auto& partition_name = args[0];
  const auto& group_name = args[1];

  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");

  auto partition = builder->FindPartition(partition_name);
  if (partition == nullptr) {
    LOG(ERROR) << "Cannot move partition " << partition_name << " to group " << group_name
               << " because it is not found.";
    return StringValue("");
  }

  if (partition->group_name() != group_name) {
    // TODO set partition group to group_name
  }

  return builder.Store();
}

Value* AddPartitionGroupFn(const char* name, State* state,
                           const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "group_name", "maximum_size" });
  if (args.empty()) return StringValue("");

  const auto& group_name = args[0];
  uint64_t maximum_size;
  if (!ParseUint(args[1], &maximum_size)) {
    ErrorAbort(state, kArgsParsingFailure,
               "maximum_size argument to resize_partition_group must be uint64");
    return StringValue("");
  }

  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");

  auto group = builder->FindGroup(group_name);
  if (group != nullptr) {
    LOG(ERROR) << "Cannot add group " << group_name << " because it already exists.";
    return StringValue("");
  }

  if (!builder->AddGroup(group_name, maximum_size)) {
    LOG(ERROR) << "Failed to add group " << group_name << " with maximum size " << maximum_size
               << ".";
    return StringValue("");
  }

  return builder.Store();
}

Value* ResizePartitionGroupFn(const char* name, State* state,
                              const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "group_name", "maximum_size" });
  if (args.empty()) return StringValue("");

  const auto& group_name = args[0];
  uint64_t maximum_size;
  if (!ParseUint(args[1], &maximum_size)) {
    ErrorAbort(state, kArgsParsingFailure,
               "maximum_size argument to resize_partition_group must be uint64");
    return StringValue("");
  }

  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");

  auto group = builder->FindGroup(group_name);
  if (group == nullptr) {
    LOG(ERROR) << "Cannot resize group " << group_name << " because it is not found.";
    return StringValue("");
  }

  if (group->maximum_size() != maximum_size) {
    // TODO resize group
  }

  return builder.Store();
}

Value* RemovePartitionGroupFn(const char* name, State* state,
                              const std::vector<std::unique_ptr<Expr>>& argv) {
  auto args = ReadStringArgs(name, state, argv, { "group_name" });
  if (args.empty()) return StringValue("");
  const auto& group_name = args[0];
  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");
  // TODO check if group is empty
  builder->RemoveGroupAndPartitions(group_name);
  return builder.Store();
}

Value* RemoveAllPartitionGroupsFn(const char* name, State* state,
                                  const std::vector<std::unique_ptr<Expr>>& argv) {
  if (argv.size() != 0) {
    ErrorAbort(state, kArgsParsingFailure, "%s expects 0 arguments, got %zu", name, argv.size());
    return StringValue("");
  }

  MetadataBuilderWrapper builder;
  if (!builder) return StringValue("");

  auto groups = builder->ListGroups();
  for (auto group : groups) {
    // TODO unmap all partitions before doing this
    builder->RemoveGroupAndPartitions(group);
  }

  return builder.Store();
}

void RegisterDynamicPartitionsFunctions() {
  RegisterFunction("unmap_partition", UnmapPartitionFn);
  RegisterFunction("map_partition", MapPartitionFn);
  RegisterFunction("resize_partition", ResizePartitionFn);
  RegisterFunction("remove_partition", RemovePartitionFn);
  RegisterFunction("add_partition", AddPartitionFn);
  RegisterFunction("move_partition", MovePartitionFn);
  RegisterFunction("add_partition_group", AddPartitionGroupFn);
  RegisterFunction("resize_partition_group", ResizePartitionGroupFn);
  RegisterFunction("remove_partition_group", RemovePartitionGroupFn);
  RegisterFunction("remove_all_partition_groups", RemoveAllPartitionGroupsFn);
}
