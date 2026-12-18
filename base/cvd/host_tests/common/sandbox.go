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
	"bytes"
	"context"
	"errors"
	"fmt"
	"log"
	"os"
	"os/exec"
	"strconv"
	"strings"
	"testing"
	"time"
)

type CommandOutput struct {
	Stdout string
	Stderr string
}

type Sandbox struct {
	ctx     context.Context
	keeper  *exec.Cmd
	pid     int
	tempdir string
	closed  bool

	keeperStderr *bytes.Buffer
	keeperDone   chan struct{}
	keeperErr    error
	nonRoot      bool
}

const (
	RequireSandboxEnv = "HOST_TESTS_REQUIRE_SANDBOX"
	NonRootEnv        = "HOST_TESTS_NONROOT"

	sandboxUserID  = 1000
	sandboxGroupID = 1000
)

func NewSandbox(t *testing.T) *Sandbox {
	nonRoot := os.Getenv(NonRootEnv) == "1"
	if err := checkPrereqs(nonRoot); err != nil {
		if os.Getenv(RequireSandboxEnv) == "1" {
			t.Fatalf("sandbox prerequisites not met and %s=1: %v", RequireSandboxEnv, err)
		}
		// t.Skipf alone is invisible unless the test runs with -test.v, which
		// would make this look indistinguishable from a pass. Log it too.
		log.Printf("[sandbox] SKIPPING %s: sandbox prerequisites not met: %v", t.Name(), err)
		t.Skipf("sandbox prerequisites not met, skipping: %v", err)
	}

	ctx := t.Context()
	s := &Sandbox{ctx: ctx, tempdir: t.TempDir(), keeperDone: make(chan struct{}), nonRoot: nonRoot}
	t.Cleanup(s.Close)

	// spawn the process that will keep the sandbox alive.
	// we use a PID namespace to ensure everything is torn down.
	unshareArgs := []string{"--user"}
	if !nonRoot {
		unshareArgs = append(unshareArgs, "--map-root-user")
	}
	unshareArgs = append(unshareArgs, "--net", "--mount", "--pid", "--fork", "--kill-child", "--mount-proc", "sleep", "infinity")
	cmd := exec.CommandContext(ctx, "unshare", unshareArgs...)
	s.keeperStderr = &bytes.Buffer{}
	cmd.Stderr = s.keeperStderr
	if err := cmd.Start(); err != nil {
		t.Fatalf("cannot create rootless user+net namespace: %v", err)
	}
	s.keeper = cmd
	// Reap the keeper here so waitReady can tell "not ready yet" apart from
	// "already dead". Close() waits on keeperDone instead of calling Wait().
	go func() {
		s.keeperErr = cmd.Wait()
		close(s.keeperDone)
	}()

	if err := s.waitReady(); err != nil {
		t.Fatalf("namespace not usable on this host: %v", err)
	}
	if err := s.setupFilesystem(); err != nil {
		t.Fatalf("failed to prepare filesystem sandbox: %v", err)
	}
	if err := s.setupNetwork(); err != nil {
		t.Fatalf("failed to prepare network sandbox: %v", err)
	}

	installDnsmasqShim(t, s)

	return s
}

func checkPrereqs(nonRoot bool) error {
	ensurePath()
	if err := checkNamespacePrereqs(nonRoot); err != nil {
		return err
	}
	return checkNetworkPrereqs()
}

func checkNamespacePrereqs(nonRoot bool) error {
	if b, err := os.ReadFile("/proc/sys/kernel/unprivileged_userns_clone"); err == nil {
		if strings.TrimSpace(string(b)) == "0" {
			return errors.New("unprivileged user namespaces are disabled (unprivileged_userns_clone=0)")
		}
	}
	if b, err := os.ReadFile("/proc/sys/kernel/apparmor_restrict_unprivileged_userns"); err == nil {
		if strings.TrimSpace(string(b)) == "1" && os.Geteuid() != 0 {
			return errors.New("unprivileged user namespaces are restricted by AppArmor " +
				"(apparmor_restrict_unprivileged_userns=1); set it to 0 to run these tests")
		}
	}
	bins := []string{"unshare", "nsenter", "sleep"}
	if nonRoot {
		bins = append(bins, "newuidmap", "newgidmap", "setcap", "id")
	}
	for _, bin := range bins {
		if _, err := exec.LookPath(bin); err != nil {
			return fmt.Errorf("required binary %q not found on PATH: %w", bin, err)
		}
	}
	if nonRoot {
		if _, _, err := readSubIDs(); err != nil {
			return err
		}
	}
	return nil
}

func readSubIDs() (int, int, error) {
	out, err := exec.Command("id", "-un").Output()
	if err != nil {
		return 0, 0, fmt.Errorf("resolving current username: %w", err)
	}
	username := strings.TrimSpace(string(out))
	uid := os.Getuid()
	subUID, err := readSubIDStart("/etc/subuid", username, uid)
	if err != nil {
		return 0, 0, err
	}
	subGID, err := readSubIDStart("/etc/subgid", username, uid)
	if err != nil {
		return 0, 0, err
	}
	return subUID, subGID, nil
}

func readSubIDStart(path, username string, id int) (int, error) {
	b, err := os.ReadFile(path)
	if err != nil {
		return 0, fmt.Errorf("reading %s: %w", path, err)
	}
	idStr := strconv.Itoa(id)
	for _, line := range strings.Split(string(b), "\n") {
		fields := strings.Split(strings.TrimSpace(line), ":")
		if len(fields) != 3 || (fields[0] != username && fields[0] != idStr) {
			continue
		}
		start, err1 := strconv.Atoi(fields[1])
		count, err2 := strconv.Atoi(fields[2])
		if err1 == nil && err2 == nil && count >= 1 {
			return start, nil
		}
	}
	return 0, fmt.Errorf("no subordinate ID range for %q (%d) in %s", username, id, path)
}

func (s *Sandbox) waitReady() error {
	deadline := time.Now().Add(5 * time.Second)
	var lastErr error
	for time.Now().Before(deadline) {
		// If the keeper is already gone there is nothing to wait for, and its
		// stderr holds the real reason
		if err := s.keeperExited(); err != nil {
			return err
		}
		if s.pid == 0 {
			pid, err := childPid(s.keeper.Process.Pid)
			if err != nil {
				lastErr = err
				time.Sleep(50 * time.Millisecond)
				continue
			}
			s.pid = pid
			if s.nonRoot {
				if err := s.mapSandboxIDs(); err != nil {
					return err
				}
			}
		}
		args := s.nsenterArgs("true")
		c := exec.CommandContext(s.ctx, args[0], args[1:]...)
		if err := c.Run(); err == nil {
			return nil
		} else {
			lastErr = err
		}
		time.Sleep(50 * time.Millisecond)
	}
	if err := s.keeperExited(); err != nil {
		return err
	}
	return fmt.Errorf("namespace did not become ready: %w", lastErr)
}

// keeperExited returns a non-nil error if the keeper process has already
// terminated, quoting whatever it wrote to stderr.
func (s *Sandbox) keeperExited() error {
	select {
	case <-s.keeperDone:
		return fmt.Errorf("the keeper process (unshare) exited before the namespace was ready: %v%s",
			s.keeperErr, s.keeperStderrSuffix())
	default:
		return nil
	}
}

func (s *Sandbox) keeperStderrSuffix() string {
	if s.keeperStderr == nil {
		return ""
	}
	out := strings.TrimSpace(s.keeperStderr.String())
	if out == "" {
		return ""
	}
	return "\n--- unshare stderr ---\n" + out
}

// we need to find the child PID since the keeper process stays in
// the host namespace.
func childPid(parent int) (int, error) {
	entries, err := os.ReadDir("/proc")
	if err != nil {
		return 0, fmt.Errorf("reading /proc: %w", err)
	}
	for _, e := range entries {
		pid, err := strconv.Atoi(e.Name())
		if err != nil {
			continue
		}
		status, err := os.ReadFile(fmt.Sprintf("/proc/%d/status", pid))
		if err != nil {
			continue
		}
		if ppidFromStatus(status) == parent {
			return pid, nil
		}
	}
	return 0, fmt.Errorf("no child of keeper pid %d found yet", parent)
}

func ppidFromStatus(status []byte) int {
	for _, line := range strings.Split(string(status), "\n") {
		if rest, ok := strings.CutPrefix(line, "PPid:"); ok {
			ppid, err := strconv.Atoi(strings.TrimSpace(rest))
			if err != nil {
				return -1
			}
			return ppid
		}
	}
	return -1
}

func (s *Sandbox) mapSandboxIDs() error {
	subUID, subGID, err := readSubIDs()
	if err != nil {
		return err
	}
	pid := strconv.Itoa(s.pid)
	userID := strconv.Itoa(sandboxUserID)
	groupID := strconv.Itoa(sandboxGroupID)
	maps := [][]string{
		{"newuidmap", pid, "0", strconv.Itoa(subUID), "1", userID, strconv.Itoa(os.Getuid()), "1"},
		{"newgidmap", pid, "0", strconv.Itoa(subGID), "1", groupID, strconv.Itoa(os.Getgid()), "1"},
	}
	for _, m := range maps {
		if out, err := exec.CommandContext(s.ctx, m[0], m[1:]...).CombinedOutput(); err != nil {
			return fmt.Errorf("%s failed: %w (%s)", m[0], err, strings.TrimSpace(string(out)))
		}
	}
	return nil
}

func (s *Sandbox) nsenterArgs(extra ...string) []string {
	base := []string{"nsenter", "-t", strconv.Itoa(s.pid), "-U", "-n", "-m", "-p"}
	if !s.nonRoot {
		base = append(base, "--preserve-credentials")
	}
	base = append(base, "--")
	return append(base, extra...)
}

func (s *Sandbox) nsenterUserArgs(extra ...string) []string {
	base := []string{
		"nsenter", "-t", strconv.Itoa(s.pid), "-U", "-n", "-m", "-p",
		"-S", strconv.Itoa(sandboxUserID), "-G", strconv.Itoa(sandboxGroupID), "--",
	}
	return append(base, extra...)
}

func (s *Sandbox) Run(args ...string) (CommandOutput, error) {
	full := s.nsenterArgs(args...)
	cmd := exec.CommandContext(s.ctx, full[0], full[1:]...)
	var outBuf, errBuf bytes.Buffer
	cmd.Stdout = &outBuf
	cmd.Stderr = &errBuf
	log.Printf("[sandbox] running: %s", strings.Join(args, " "))
	err := cmd.Run()
	out := CommandOutput{Stdout: outBuf.String(), Stderr: errBuf.String()}
	if err != nil {
		return out, fmt.Errorf("command %q failed: %w (stderr: %s)", strings.Join(args, " "), err, strings.TrimSpace(errBuf.String()))
	}
	return out, nil
}

func (s *Sandbox) Close() {
	if s.closed {
		return
	}
	s.closed = true
	if s.keeper != nil && s.keeper.Process != nil {
		s.keeper.Process.Kill()
		<-s.keeperDone
	}
}
