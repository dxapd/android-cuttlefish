//
// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "cuttlefish/host/commands/assemble_cvd/ap_network_changed.h"

#include <string>
#include <unordered_map>

#include "cuttlefish/files/file_exists.h"
#include "cuttlefish/host/libs/config/ap_boot_flow.h"
#include "cuttlefish/host/libs/config/cuttlefish_config.h"
#include "cuttlefish/host/libs/config/openwrt_args.h"

namespace cuttlefish {
namespace {

// OpenWRT arguments that configure the Wi-Fi AP VM's WAN networking
// (bridged_wifi_tap, wan_gateway, wan_ipaddr, wan_broadcast). Excludes
// webrtc_device_id, which is not a network addressing setting.
std::unordered_map<std::string, std::string> ApNetworkArgs(
    const CuttlefishConfig::InstanceSpecific& instance) {
  std::unordered_map<std::string, std::string> args =
      OpenwrtArgsFromConfig(instance);
  args.erase("webrtc_device_id");
  return args;
}

}  // namespace

bool ApNetworkChanged(const CuttlefishConfig& previous,
                      const CuttlefishConfig& current) {
  for (const CuttlefishConfig::InstanceSpecific& previous_instance :
       previous.Instances()) {
    for (const CuttlefishConfig::InstanceSpecific& instance :
         current.Instances()) {
      if (instance.id() != previous_instance.id()) {
        continue;
      }
      if (instance.ap_boot_flow() == APBootFlow::None &&
          previous_instance.ap_boot_flow() == APBootFlow::None) {
        break;
      }
      if (ApNetworkArgs(instance) != ApNetworkArgs(previous_instance)) {
        return true;
      }
      break;
    }
  }
  return false;
}

bool ApNetworkChanged(const std::string& previous_config_path,
                      const CuttlefishConfig& current) {
  if (!FileExists(previous_config_path)) {
    return false;
  }
  CuttlefishConfig previous;
  if (!previous.LoadFromFile(previous_config_path.c_str())) {
    return false;
  }
  return ApNetworkChanged(previous, current);
}

}  // namespace cuttlefish
