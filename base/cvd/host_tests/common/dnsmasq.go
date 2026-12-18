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

package common

import (
	_ "embed"
	"os"
	"path/filepath"
	"testing"
)

//go:embed dnsmasq_shim.sh
var dnsmasqShimScript []byte

const installTrustedDnsmasqScript = `set -e
mkdir -p /run/host-sbin /run/new-sbin
mount --bind /usr/sbin /run/host-sbin
for f in /run/host-sbin/*; do
	[ -e "$f" ] || [ -L "$f" ] || continue
	name="${f##*/}"
	[ "$name" = "dnsmasq" ] && continue
	if [ -L "$f" ]; then
		ln -s "$(readlink "$f")" "/run/new-sbin/$name"
	else
		ln -s "$f" "/run/new-sbin/$name"
	fi
done
cp "$1" /run/new-sbin/dnsmasq
chmod 0755 /run/new-sbin/dnsmasq
mount --bind /run/new-sbin /usr/sbin`

func installDnsmasqShim(t *testing.T, s *Sandbox) {
	dir := filepath.Join(s.tempdir, "shim")
	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatalf("creating dnsmasq shim dir: %v", err)
	}
	shimPath := filepath.Join(dir, "dnsmasq")
	if err := os.WriteFile(shimPath, dnsmasqShimScript, 0o755); err != nil {
		t.Fatalf("writing dnsmasq shim: %v", err)
	}
	if s.nonRoot {
		if _, err := s.Run("sh", "-c", installTrustedDnsmasqScript, "sh", shimPath); err != nil {
			t.Fatalf("installing dnsmasq shim in /usr/sbin: %v", err)
		}
		return
	}
	os.Setenv("PATH", dir+string(os.PathListSeparator)+os.Getenv("PATH"))
}
