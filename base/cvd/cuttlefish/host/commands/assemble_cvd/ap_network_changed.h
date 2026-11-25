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

#pragma once

#include <string>

#include "cuttlefish/host/libs/config/cuttlefish_config.h"

namespace cuttlefish {

// Returns true if any matching instance with a Wi-Fi AP has different OpenWRT
// network arguments between `previous` and `current`.
bool ApNetworkChanged(const CuttlefishConfig& previous,
                      const CuttlefishConfig& current);

// Loads the previous config from `previous_config_path` and checks whether any
// matching instance's Wi-Fi AP network arguments changed. Returns false if the
// previous config does not exist or cannot be loaded.
bool ApNetworkChanged(const std::string& previous_config_path,
                      const CuttlefishConfig& current);

}  // namespace cuttlefish
