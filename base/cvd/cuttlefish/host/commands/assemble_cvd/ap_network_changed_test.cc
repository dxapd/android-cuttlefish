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

#include "android-base/file.h"
#include "gtest/gtest.h"

#include "cuttlefish/host/libs/config/ap_boot_flow.h"
#include "cuttlefish/host/libs/config/cuttlefish_config.h"

namespace cuttlefish {
namespace {

void ConfigureInstance(CuttlefishConfig& config, int instance_num,
                       APBootFlow ap_boot_flow, bool use_cvdalloc,
                       bool use_bridged_wifi_tap,
                       const std::string& webrtc_device_id = "cvd-1") {
  CuttlefishConfig::MutableInstanceSpecific instance =
      config.ForInstance(instance_num);
  instance.set_ap_boot_flow(ap_boot_flow);
  instance.set_use_cvdalloc(use_cvdalloc);
  instance.set_use_bridged_wifi_tap(use_bridged_wifi_tap);
  instance.set_webrtc_device_id(webrtc_device_id);
}

TEST(ApNetworkChangedTest, UnchangedConfigReturnsFalse) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);

  EXPECT_FALSE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, UseCvdallocFalseToTrueReturnsTrue) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);

  EXPECT_TRUE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, UseCvdallocTrueToFalseReturnsTrue) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);

  EXPECT_TRUE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, BridgedWifiTapChangeReturnsTrue) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/true);

  EXPECT_TRUE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, WebrtcDeviceIdChangeOnlyReturnsFalse) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false,
                    "cvd-1");
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false,
                    "custom-device-id");

  EXPECT_FALSE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, InstanceWithoutApIgnored) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::None, /*use_cvdalloc=*/false,
                    /*use_bridged_wifi_tap=*/false);
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::None, /*use_cvdalloc=*/true,
                    /*use_bridged_wifi_tap=*/false);

  EXPECT_FALSE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, MultiInstanceIgnoresNonApInstanceChange) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  ConfigureInstance(previous, 2, APBootFlow::None, /*use_cvdalloc=*/false,
                    /*use_bridged_wifi_tap=*/false);

  CuttlefishConfig non_ap_changed;
  ConfigureInstance(non_ap_changed, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  ConfigureInstance(non_ap_changed, 2, APBootFlow::None, /*use_cvdalloc=*/true,
                    /*use_bridged_wifi_tap=*/false);
  EXPECT_FALSE(ApNetworkChanged(previous, non_ap_changed));

  CuttlefishConfig ap_changed;
  ConfigureInstance(ap_changed, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);
  ConfigureInstance(ap_changed, 2, APBootFlow::None, /*use_cvdalloc=*/false,
                    /*use_bridged_wifi_tap=*/false);
  EXPECT_TRUE(ApNetworkChanged(previous, ap_changed));
}

TEST(ApNetworkChangedTest, ApDisabledDuringNetworkFlipReturnsTrue) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::Grub, /*use_cvdalloc=*/false,
                    /*use_bridged_wifi_tap=*/false);
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::None, /*use_cvdalloc=*/true,
                    /*use_bridged_wifi_tap=*/false);

  EXPECT_TRUE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, ApEnabledDuringNetworkFlipReturnsTrue) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::None, /*use_cvdalloc=*/false,
                    /*use_bridged_wifi_tap=*/false);

  CuttlefishConfig unchanged_network;
  ConfigureInstance(unchanged_network, 1, APBootFlow::Grub,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  EXPECT_FALSE(ApNetworkChanged(previous, unchanged_network));

  CuttlefishConfig flipped_network;
  ConfigureInstance(flipped_network, 1, APBootFlow::Grub,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);
  EXPECT_TRUE(ApNetworkChanged(previous, flipped_network));
}

TEST(ApNetworkChangedTest, OldFormatPreviousConfigHandledGracefully) {
  TemporaryDir tmp;
  const std::string path = std::string(tmp.path) + "/cuttlefish_config.json";
  ASSERT_TRUE(
      android::base::WriteStringToFile(R"({"instances": {"1": {}}})", path));

  CuttlefishConfig static_tap;
  ConfigureInstance(static_tap, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  EXPECT_FALSE(ApNetworkChanged(path, static_tap));

  CuttlefishConfig cvdalloc;
  ConfigureInstance(cvdalloc, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);
  EXPECT_TRUE(ApNetworkChanged(path, cvdalloc));
}

TEST(ApNetworkChangedTest, NonMatchingInstanceIdsReturnFalse) {
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false);
  CuttlefishConfig current;
  ConfigureInstance(current, 2, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);

  EXPECT_FALSE(ApNetworkChanged(previous, current));
}

TEST(ApNetworkChangedTest, MissingPreviousConfigFileReturnsFalse) {
  TemporaryDir tmp;
  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);

  EXPECT_FALSE(
      ApNetworkChanged(std::string(tmp.path) + "/missing.json", current));
}

TEST(ApNetworkChangedTest, CorruptPreviousConfigFileReturnsFalse) {
  TemporaryDir tmp;
  const std::string path = std::string(tmp.path) + "/cuttlefish_config.json";
  ASSERT_TRUE(android::base::WriteStringToFile("{not valid json", path));

  CuttlefishConfig current;
  ConfigureInstance(current, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false);

  EXPECT_FALSE(ApNetworkChanged(path, current));
}

TEST(ApNetworkChangedTest, LoadsPreviousConfigFromFile) {
  TemporaryDir tmp;
  const std::string path = std::string(tmp.path) + "/cuttlefish_config.json";
  CuttlefishConfig previous;
  ConfigureInstance(previous, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false,
                    "cvd-1");
  ASSERT_TRUE(previous.SaveToFile(path));

  CuttlefishConfig same_network;
  ConfigureInstance(same_network, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/false, /*use_bridged_wifi_tap=*/false,
                    "renamed-device");
  EXPECT_FALSE(ApNetworkChanged(path, same_network));

  CuttlefishConfig changed_network;
  ConfigureInstance(changed_network, 1, APBootFlow::LegacyDirect,
                    /*use_cvdalloc=*/true, /*use_bridged_wifi_tap=*/false,
                    "cvd-1");
  EXPECT_TRUE(ApNetworkChanged(path, changed_network));
}

}  // namespace
}  // namespace cuttlefish
