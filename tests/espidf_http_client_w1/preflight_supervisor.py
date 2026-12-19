"""Dormant host supervisor candidate. Only the fake backend is exercised here.

The real backend is deliberately inaccessible until a separate reviewed change
binds trusted activation and independent runner evidence. A container's own
reports never constitute isolation or cleanup evidence.
"""
import hashlib
import json
import os
from pathlib import Path
import selectors
import socket
import subprocess
import threading
import time
import unittest


IMAGE = "docker.io/library/busybox@sha256:47e8a8e752c64dd4f9135800f970f5a666ad53e2d3fea8e2fba8eea4ebe6fb1a"
CONFIG = "sha256:9b33facfe58c177d5196bb06716b5f753272a42b51f923e946122a56d4675fb2"
PLATFORM = "linux/amd64"
LIMITS = {"pids.max": "16", "memory.max": "67108864", "memory.swap.max": "0",
          "cpu.max": "25000 100000"}
POLICY = {"uid": 65534, "gid": 65534, "cap_drop": ["ALL"], "no_new_privileges": True,
          "read_only_rootfs": True, "privileged": False, "host_namespace_sharing": False,
          "host_binds": [], "published_ports": [], "network_mode": "none",
          "daemon_socket": False, "credential_injection": False,
          "network_capable_descriptors": False, "host_service_access": False,
          "pids_max": 16, "memory_max_bytes": 67108864, "memory_swap_max_bytes": 0,
          "cpu_max": "25000 100000", "stdout_max_bytes": 4096, "stderr_max_bytes": 4096}
FIXTURES = {"P01": "printf 'P01 stdout\\n'; printf 'P01 stderr\\n' >&2; exit 0",
            "P02": "sleep 30 & wait"}
EXPECTED_OUTPUT = {"P01": (b"P01 stdout\n", b"P01 stderr\n"), "P02": (b"", b"")}
CASE_NS = 3_000_000_000
CLEANUP_NS = 5_000_000_000
OUTPUT_CAP = 4096
SETUP_NS = 10_000_000_000
POLL_NS = 10_000_000
POLICY_DIGEST = hashlib.sha256(json.dumps(POLICY, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


class EvidenceError(RuntimeError):
    pass


def require_activation():
    # A future reviewed change must establish trusted exact-commit materialization,
    # single-attempt approval and independent effective runner controls. There is
    # intentionally no flag, environment variable, input or injectable override.
    raise EvidenceError("PRE_EXEC_STOP: activation not admitted")


def output_receipt(raw):
    return {"hex": raw.hex(), "bytes": len(raw), "sha256": hashlib.sha256(raw).hexdigest()}


def valid_setup(evidence, identity):
    return (isinstance(evidence, dict) and evidence.get("identity") == identity
            and evidence.get("image") == IMAGE and evidence.get("config") == CONFIG
            and evidence.get("platform") == PLATFORM and evidence.get("policy_digest") == POLICY_DIGEST
            and evidence.get("limits") == LIMITS and evidence.get("effective_policy") == POLICY
            and all(evidence.get(key) is True for key in ("independent", "inert_waiting",
                      "trusted_runner", "bounded_output", "watchdog", "termination_available")))


def create_arguments(case):
    """Fixed argv. The shell script is constant source, never evaluated host input.

    PID 1 waits on stdin until the host releases the case. This setup phase
    exists only to allow independent live readback before case execution.
    """
    script = 'IFS= read -r gate || exit 125; [ "$gate" = RELEASE ] || exit 125; ' + FIXTURES[case]
    return ("create", "--pull=never", "--platform", PLATFORM, "--network=none", "--ipc=private",
            "--cgroupns=private", "--user=65534:65534", "--cap-drop=ALL",
            "--security-opt=no-new-privileges:true", "--read-only", "--pids-limit=16",
            "--memory=64m", "--memory-swap=64m", "--cpus=0.25", "--log-driver=none",
            "--interactive", "--entrypoint=/bin/sh", IMAGE, "-c", script)


class BoundedCapture:
    """Linux nonblocking pipe capture with separate hard byte caps."""

    def __init__(self, process, cap):
        self.process = process
        self.cap = cap
        self.selector = selectors.DefaultSelector()
        self.buffers = {"stdout": bytearray(), "stderr": bytearray()}
        self.overflow = False
        for name in self.buffers:
            stream = getattr(process, name)
            os.set_blocking(stream.fileno(), False)
            self.selector.register(stream, selectors.EVENT_READ, name)

    def read(self, timeout=0):
        for key, _ in self.selector.select(timeout):
            buffer = self.buffers[key.data]
            raw = os.read(key.fd, min(4096, self.cap - len(buffer) + 1))
            if not raw:
                self.selector.unregister(key.fileobj)
                continue
            size = self.cap - len(buffer)
            buffer.extend(raw[:size])
            if len(raw) > size:
                self.overflow = True
                self.selector.unregister(key.fileobj)

    @property
    def complete(self):
        return not self.selector.get_map() and not self.overflow

    def close(self):
        self.selector.close()
        for stream in (self.process.stdin, self.process.stdout, self.process.stderr):
            if stream is not None:
                stream.close()


class DockerBackend:
    """Real host operations, dormant behind the immutable activation denial.

    Independent runner boundary evidence and trusted materialization are future
    admission dependencies. No caller can supply them to enable this backend.
    The supervisor never pulls, invokes Docker in the subject, or removes a
    container before independently observing its pinned cgroup empty.
    """

    def __init__(self):
        require_activation()
        self.container = None
        self.capture = None
        self.cgroup = None
        self.cgroup_fd = None
        self.identity = None

    @staticmethod
    def now():
        return time.monotonic_ns()

    @staticmethod
    def sleep_until(when):
        time.sleep(max(0, when - time.monotonic_ns()) / 1e9)

    def wait_deadline(self, deadline, cancelled, ready):
        ready.set()
        while not cancelled.is_set():
            remaining = deadline - self.now()
            if remaining <= 0:
                return True
            cancelled.wait(remaining / 1e9)
        return False

    def wake_watchdog(self):
        # The real waiter uses the cancellation Event directly.
        pass

    def command(self, args, deadline):
        require_activation()
        if self.now() >= deadline:
            raise EvidenceError("control deadline expired")
        # Only internal fixed argv and validated container IDs reach this method.
        process = subprocess.Popen(("/usr/bin/docker", "--host=unix:///var/run/docker.sock", *args),
                                   stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   env={"PATH": "/usr/bin:/bin", "LANG": "C"}, close_fds=True)
        capture = BoundedCapture(process, 65536)
        try:
            while not capture.complete or process.poll() is None:
                remaining = deadline - self.now()
                if remaining <= 0 or capture.overflow:
                    raise EvidenceError("control timeout or overflow")
                capture.read(min(remaining / 1e9, 0.01))
            if process.returncode != 0:
                raise EvidenceError("engine control failed")
            return bytes(capture.buffers["stdout"])
        finally:
            if process.poll() is None:
                process.kill()
            process.wait(timeout=1)
            capture.close()

    def inspect(self, deadline):
        return json.loads(self.command(("inspect", "--type=container", self.container), deadline))[0]

    def prepare(self, case, deadline):
        require_activation()
        image = json.loads(self.command(("image", "inspect", IMAGE), deadline))[0]
        if (image.get("Id") != CONFIG or image.get("Os") != "linux" or image.get("Architecture") != "amd64"
                or IMAGE not in image.get("RepoDigests", [])):
            raise EvidenceError("resolved image mismatch")
        container = self.command(create_arguments(case), deadline).decode("ascii").strip()
        if len(container) != 64 or any(c not in "0123456789abcdef" for c in container):
            raise EvidenceError("invalid container identity")
        self.container = container
        process = subprocess.Popen(("/usr/bin/docker", "--host=unix:///var/run/docker.sock", "start", "-ai", self.container),
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   env={"PATH": "/usr/bin:/bin", "LANG": "C"}, close_fds=True)
        self.capture = BoundedCapture(process, OUTPUT_CAP)
        state = self.inspect(deadline)
        pid = state["State"]["Pid"]
        if type(pid) is not int or pid <= 0 or state["Id"] != self.container:
            raise EvidenceError("live setup identity missing")
        proc = Path("/proc") / str(pid)
        membership = (proc / "cgroup").read_text().splitlines()
        if len(membership) != 1 or not membership[0].startswith("0::/"):
            raise EvidenceError("unified cgroup identity missing")
        root = Path("/sys/fs/cgroup").resolve()
        self.cgroup = (root / membership[0][4:]).resolve(strict=True)
        if not self.cgroup.is_relative_to(root) or self.cgroup == root:
            raise EvidenceError("unsafe cgroup identity")
        self.cgroup_fd = os.open(self.cgroup, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
        stat = os.fstat(self.cgroup_fd)
        self.identity = (self.container, stat.st_dev, stat.st_ino)
        # The live setup readback is intentionally never promoted into trusted
        # evidence without the separately reviewed observer. Engine inspect and
        # cgroup values alone cannot prove no host services, inherited FDs or
        # enforceability of the watchdog. This stops BEFORE release.
        limits = {key: self.read_cgroup(key).strip() for key in LIMITS}
        host = state["HostConfig"]
        config = state["Config"]
        if (config["User"] != "65534:65534" or config["Tty"] or not config["OpenStdin"]
                or state["Image"] != CONFIG or config["Entrypoint"] != ["/bin/sh"]
                or config["Cmd"] != list(create_arguments(case)[-2:])
                or host["NetworkMode"] != "none" or host["Privileged"] or not host["ReadonlyRootfs"]
                or host["CapDrop"] != ["ALL"] or host.get("CapAdd") or host.get("Binds") or state["Mounts"]
                or host.get("PortBindings") or host.get("Devices") or host.get("DeviceRequests")
                or host.get("PidMode") or host.get("IpcMode") != "private"
                or host.get("CgroupnsMode") != "private" or host.get("UTSMode")
                or host.get("SecurityOpt") != ["no-new-privileges:true"]
                or host["PidsLimit"] != 16 or host["Memory"] != 67108864
                or host["MemorySwap"] != 67108864 or host["NanoCpus"] != 250000000):
            raise EvidenceError("engine setup policy mismatch")
        return self.identity, {"identity": self.identity, "image": IMAGE, "config": CONFIG,
                               "platform": PLATFORM, "limits": limits, "independent": False}

    def read_cgroup(self, name):
        # Bind observations to the open directory, not a newly resolved path.
        fd = os.open(name, os.O_RDONLY | os.O_NOFOLLOW, dir_fd=self.cgroup_fd)
        with os.fdopen(fd, "rb") as stream:
            raw = stream.read(4097)
        if len(raw) > 4096:
            raise EvidenceError("cgroup readback overflow")
        return raw.decode("ascii")

    def release(self, deadline):
        require_activation()
        stream = self.capture.process.stdin
        os.set_blocking(stream.fileno(), False)
        if self.now() >= deadline:
            raise EvidenceError("release deadline expired")
        # The fixed gate message fits in one pipe write. Never block or retry
        # a partial release, because its delivery state is then uncertain.
        if os.write(stream.fileno(), b"RELEASE\n") != len(b"RELEASE\n"):
            raise EvidenceError("partial gate release")
        stream.close()

    def observe(self, deadline):
        require_activation()
        if self.capture:
            self.capture.read()
        state = self.inspect(deadline)["State"]
        stat = os.fstat(self.cgroup_fd)
        current = self.cgroup.stat()
        if (current.st_dev, current.st_ino) != (stat.st_dev, stat.st_ino):
            raise EvidenceError("cgroup path identity changed")
        identity = (self.container, stat.st_dev, stat.st_ino)
        events = dict(line.split() for line in self.read_cgroup("cgroup.events").splitlines())
        processes = self.read_cgroup("cgroup.procs").splitlines()
        return {"identity": identity, "time_ns": self.now(), "live_count": len(processes),
                "populated": int(events["populated"]), "independent": True,
                "engine_running": state["Running"], "engine_exit": state["ExitCode"],
                "stdout": bytes(self.capture.buffers["stdout"]), "stderr": bytes(self.capture.buffers["stderr"]),
                "overflow": self.capture.overflow, "capture_complete": self.capture.complete}

    def terminate(self, deadline, evidence):
        """One host-only engine request; record send and reply independently.

        The validated container ID is the only variable in this fixed local
        request. A completed sendall is observed transport delivery, not proof
        of engine acceptance. A partial/failed send remains unknown. No retry.
        """
        require_activation()
        if not self.container or len(self.container) != 64 or any(c not in "0123456789abcdef" for c in self.container):
            raise EvidenceError("invalid termination target")
        request = (f"POST /containers/{self.container}/kill?signal=KILL HTTP/1.1\r\n"
                   "Host: localhost\r\nConnection: close\r\nContent-Length: 0\r\n\r\n").encode("ascii")

        def remaining():
            seconds = (deadline - self.now()) / 1e9
            if seconds <= 0:
                raise EvidenceError("termination control deadline expired")
            return seconds

        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as channel:
            channel.settimeout(remaining())
            channel.connect("/var/run/docker.sock")
            channel.settimeout(remaining())
            evidence["send_started_ns"] = self.now()
            channel.sendall(request)
            evidence["request_sent_ns"] = self.now()
            # Bound both bytes and total response time, including partial reads.
            response = bytearray()
            while b"\r\n\r\n" not in response:
                channel.settimeout(remaining())
                raw = channel.recv(min(1024, 8193 - len(response)))
                if not raw or len(response) + len(raw) > 8192:
                    raise EvidenceError("incomplete or oversized engine response")
                response.extend(raw)
            status = response.split(b"\r\n", 1)[0].split(b" ", 2)
            if len(status) < 2 or status[0] not in (b"HTTP/1.0", b"HTTP/1.1") or len(status[1]) != 3 or not status[1].isdigit():
                raise EvidenceError("invalid engine response status")
            evidence["engine_response_ns"] = self.now()
            evidence["engine_response_status"] = int(status[1])
            if evidence["engine_response_status"] != 204:
                raise EvidenceError("engine did not acknowledge termination")

    def finish_capture(self, deadline):
        require_activation()
        while self.capture.process.poll() is None or not self.capture.complete:
            if self.now() >= deadline or self.capture.overflow:
                raise EvidenceError("attach capture incomplete")
            self.capture.read(0.001)
        self.capture.process.wait(timeout=1)
        self.capture.close()

    def close_host_handles(self):
        """Handle retirement is independent of successful subject cleanup."""
        try:
            if self.capture is not None:
                process = self.capture.process
                if process.poll() is None:
                    process.kill()
                process.wait(timeout=1)
                self.capture.close()
        finally:
            if self.cgroup_fd is not None:
                os.close(self.cgroup_fd)
                self.cgroup_fd = None


class DeadlineWatchdog:
    """Independent deadline owner and one-shot termination arbitration.

    No lock is held over backend I/O. The main path may be blocked in release
    or observe while this worker initiates termination. Receipt timestamps are
    distinct from the local claim of the only termination attempt.
    """

    def __init__(self, backend):
        self.backend = backend
        self.lock = threading.Lock()
        self.cancelled = threading.Event()
        self.ready = threading.Event()
        self.completed = threading.Event()
        self.termination_done = threading.Event()
        self.thread = None
        self.deadline = None
        self.first = None
        self.termination = None
        self.wake_ns = None
        self.lateness_ns = None

    def fail(self, result, reason):
        with self.lock:
            if self.first is None:
                self.first = (result, reason)

    def terminate_once(self, owner):
        with self.lock:
            if self.termination is not None:
                return
            claimed = self.backend.now()
            self.termination = {"owner": owner, "claimed_ns": claimed}
        # Keep the original cleanup budget even if transport delivery is late.
        control_deadline = min(claimed, self.deadline if self.deadline is not None else claimed) + CLEANUP_NS
        evidence = {}
        try:
            self.backend.terminate(control_deadline, evidence)
        except (EvidenceError, OSError, ValueError, subprocess.SubprocessError) as exc:
            evidence["error"] = str(exc)
            self.fail("EVIDENCE_GAP", "termination request or response incomplete")
        finally:
            with self.lock:
                self.termination.update(evidence)
            self.termination_done.set()

    def arm(self, deadline):
        self.deadline = deadline
        self.thread = threading.Thread(target=self._watch, name="preflight-deadline", daemon=True)
        self.thread.start()
        if not self.ready.wait(1) or self.completed.is_set() or self.backend.now() >= deadline:
            raise EvidenceError("independent watchdog not ready before release")

    def _watch(self):
        try:
            if self.backend.wait_deadline(self.deadline, self.cancelled, self.ready):
                self.wake_ns = self.backend.now()
                self.lateness_ns = max(0, self.wake_ns - self.deadline)
                if self.wake_ns < self.deadline:
                    self.fail("EVIDENCE_GAP", "watchdog returned before deadline")
                elif self.lateness_ns:
                    # No approved scheduling tolerance exists. Retain the
                    # measured lateness as a gap, still intervene once, and
                    # never require send/reply timestamps to equal the deadline.
                    self.fail("EVIDENCE_GAP", "watchdog woke after deadline")
                self.terminate_once("watchdog")
        except (EvidenceError, OSError, ValueError, subprocess.SubprocessError) as exc:
            self.fail("EVIDENCE_GAP", str(exc))
            self.terminate_once("watchdog")
        finally:
            self.completed.set()

    def stop(self):
        self.cancelled.set()
        self.backend.wake_watchdog()
        if self.thread is not None:
            self.thread.join(timeout=1)
            if self.thread.is_alive():
                self.fail("EVIDENCE_GAP", "watchdog did not retire")
                return False
        return True

    def wait_for_termination(self):
        # The request is already claimed or will be claimed by the deadline
        # worker. Never reissue it. A bounded wait failure is missing evidence.
        remaining = (self.deadline + CLEANUP_NS - self.backend.now()) / 1e9
        if remaining <= 0 or not self.termination_done.wait(remaining):
            self.fail("EVIDENCE_GAP", "termination observation deadline expired")
            return False
        return True


def run_case(backend, case):
    """Shared host supervisor sequencing; real backend remains dormant.

    All times are absolute monotonic nanoseconds. The backend must honor each
    absolute deadline. First failure is retained while termination/cleanup is
    attempted once. A missing or disappearing cgroup never proves cleanup.
    """
    receipt = {"case": case, "runtime": "NOT_RUN", "result": "PRE_EXEC_STOP", "reason": None,
               "engine_status_source": "engine inspect", "cleanup": None, "termination_ns": None}
    identity = None
    released = False
    last = None
    watchdog = DeadlineWatchdog(backend)
    fail = watchdog.fail

    def sample(deadline):
        nonlocal last
        data = backend.observe(deadline)
        if (data["identity"] != identity or data.get("independent") is not True
                or type(data["time_ns"]) is not int or data["time_ns"] > backend.now()
                or (last is not None and data["time_ns"] < last["time_ns"])):
            raise EvidenceError("observation identity/source mismatch")
        if (type(data["populated"]) is not int or data["populated"] not in (0, 1)
                or type(data["live_count"]) is not int or data["live_count"] < 0
                or type(data["engine_running"]) is not bool
                or type(data["engine_exit"]) is not int
                or any(type(data[k]) is not bytes for k in ("stdout", "stderr"))
                or any(type(data[k]) is not bool for k in ("overflow", "capture_complete"))):
            raise EvidenceError("malformed observation")
        if data["populated"] == 0 and (data["live_count"] or data["engine_running"]):
            raise EvidenceError("contradictory empty cgroup observation")
        last = data
        if data["overflow"] or any(len(data[k]) > OUTPUT_CAP for k in ("stdout", "stderr")):
            fail("EVIDENCE_GAP", "output overflow")
            receipt["overflow"] = True
        return data

    def terminate_once():
        watchdog.terminate_once("main")

    try:
        if case not in FIXTURES:
            raise EvidenceError("unknown fixed case")
        identity, setup = backend.prepare(case, backend.now() + SETUP_NS)
        receipt["identity"] = identity
        receipt["setup"] = setup
        if not valid_setup(setup, identity):
            raise EvidenceError("prelaunch identity, limits or boundary evidence missing")
        receipt["start_ns"] = backend.now()
        deadline = receipt["start_ns"] + CASE_NS
        receipt["deadline_ns"] = deadline
        watchdog.arm(deadline)
        released = True
        # A failed release may have delivered bytes, so treat it as post-launch
        # uncertainty and retain the same single cleanup path.
        backend.release(deadline)
        tree_live = False
        while backend.now() < deadline:
            data = sample(deadline)
            if data["time_ns"] < deadline and data["engine_running"] and data["live_count"] >= 2:
                tree_live = True
                receipt.setdefault("live_tree", {"identity": identity, "observed_ns": data["time_ns"],
                                                 "process_count": data["live_count"]})
            if watchdog.first or not data["engine_running"]:
                break
            backend.sleep_until(min(deadline, backend.now() + POLL_NS))
        if case == "P02":
            if not tree_live:
                fail("EVIDENCE_GAP", "live process tree not independently observed")
            if (last is not None and not last["engine_running"]
                    and (watchdog.termination is None or last["time_ns"] < deadline)):
                fail("FAIL", "P02 exited before external deadline termination")
            if not watchdog.first:
                backend.sleep_until(deadline)
                watchdog.wait_for_termination()
        elif last is None or last["engine_running"] or backend.now() >= deadline:
            fail("FAIL", "P01 deadline expired")
        elif last["engine_exit"] != 0:
            fail("FAIL", "unexpected P01 engine exit")
    except (EvidenceError, OSError, ValueError, KeyError, IndexError, subprocess.SubprocessError) as exc:
        fail("EVIDENCE_GAP" if released else "PRE_EXEC_STOP", str(exc))
    finally:
        # A setup error may occur after container creation but before returning
        # the pinned cgroup identity. Stop the known container once; absence of
        # the cgroup identity makes independent cleanup unprovable.
        if identity is None and getattr(backend, "container", None):
            receipt["container"] = backend.container
            try:
                terminate_once()
            except (EvidenceError, OSError, ValueError, subprocess.SubprocessError):
                receipt["setup_cleanup"] = "EVIDENCE_GAP"
        if identity is not None:
            try:
                if watchdog.first and (last is None or last["engine_running"]):
                    terminate_once()
                # Stop only after a validated exit or a termination claim. The
                # worker remains armed while release/observe are stuck.
                if watchdog.termination is not None and watchdog.deadline is not None:
                    watchdog.wait_for_termination()
                watchdog.stop()
                termination = watchdog.termination
                if termination is not None:
                    receipt["termination"] = dict(termination)
                    sent = termination.get("request_sent_ns")
                    response = termination.get("engine_response_ns")
                    receipt["termination_ns"] = sent
                    cleanup_deadline = termination["claimed_ns"] + CLEANUP_NS
                    if watchdog.deadline is not None:
                        cleanup_deadline = min(cleanup_deadline, watchdog.deadline + CLEANUP_NS)
                    if (type(sent) is not int or type(response) is not int
                            or not termination["claimed_ns"] <= sent <= response <= cleanup_deadline
                            or termination.get("engine_response_status") != 204):
                        fail("EVIDENCE_GAP", "termination transport or engine response missing")
                    else:
                        cleanup_deadline = min(cleanup_deadline, sent + CLEANUP_NS)
                else:
                    cleanup_deadline = backend.now() + CLEANUP_NS
                while backend.now() < cleanup_deadline:
                    data = sample(cleanup_deadline)
                    if (data["populated"] == 0 and data["live_count"] == 0 and not data["engine_running"]
                            and data["time_ns"] <= cleanup_deadline and data["capture_complete"]):
                        backend.finish_capture(cleanup_deadline)
                        receipt["cleanup"] = {"source": "host cgroup.events", "identity": identity,
                                              "populated": 0, "observed_ns": data["time_ns"]}
                        break
                    backend.sleep_until(min(cleanup_deadline, backend.now() + POLL_NS))
                if receipt["cleanup"] is None:
                    fail("EVIDENCE_GAP", "independent same-cgroup cleanup missing")
            except (EvidenceError, OSError, ValueError, KeyError, IndexError, subprocess.SubprocessError) as exc:
                fail("EVIDENCE_GAP", str(exc))
        watchdog.stop()
        receipt["watchdog_wake_ns"] = watchdog.wake_ns
        receipt["watchdog_lateness_ns"] = watchdog.lateness_ns
        if watchdog.termination is not None:
            receipt["termination"] = dict(watchdog.termination)
            receipt["termination_ns"] = watchdog.termination.get("request_sent_ns")
        try:
            backend.close_host_handles()
        except (EvidenceError, OSError, subprocess.SubprocessError) as exc:
            receipt["host_handle_cleanup"] = "EVIDENCE_GAP"
            fail("EVIDENCE_GAP", str(exc))
    if last is not None:
        receipt["stdout"] = output_receipt(last["stdout"][:OUTPUT_CAP])
        receipt["stderr"] = output_receipt(last["stderr"][:OUTPUT_CAP])
        receipt["overflow"] = receipt.get("overflow", False)
        receipt["capture_complete"] = last["capture_complete"] and not receipt["overflow"]
        receipt["engine_exit"] = last["engine_exit"] if not last["engine_running"] else None
        if released and case == "P02" and not watchdog.first and receipt["engine_exit"] != 137:
            fail("EVIDENCE_GAP", "unexpected engine status after termination")
        if released and not watchdog.first and (last["stdout"], last["stderr"]) != EXPECTED_OUTPUT[case]:
            fail("FAIL", "unexpected case output")
    receipt["end_ns"] = backend.now()
    if "start_ns" in receipt:
        receipt["elapsed_ns"] = receipt["end_ns"] - receipt["start_ns"]
    # Even matching evidence only yields a candidate receipt, never runtime PASS.
    receipt["result"], receipt["reason"] = watchdog.first or ("EVIDENCE_GAP", "activation and runner unverified")
    return receipt


def run_live():
    """No entry point can admit real execution in this revision."""
    require_activation()
    receipts = []
    for case in FIXTURES:
        receipt = run_case(DockerBackend(), case)
        receipts.append(receipt)
        # No runtime PASS or next-case admission exists in this revision.
        break
    return receipts


class FakeBackend:
    """Deterministic synthetic records; no subprocess, filesystem or clock reads."""

    def __init__(self, case, fault=None):
        self.case, self.fault = case, fault
        self.clock = 0
        self.identity = ("synthetic", 1, 2)
        self.calls = []
        self.released = False
        self.killed = False
        self.condition = threading.Condition()
        self.termination_event = threading.Event()
        self.watchdog_waiting = threading.Event()

    def now(self):
        return self.clock

    def sleep_until(self, when):
        with self.condition:
            self.clock = max(self.clock, when)
            self.condition.notify_all()

    def wait_deadline(self, deadline, cancelled, ready):
        with self.condition:
            self.watchdog_waiting.set()
            ready.set()
            self.condition.wait_for(lambda: self.clock >= deadline or cancelled.is_set(), timeout=2)
            return not cancelled.is_set() and self.clock >= deadline

    def wake_watchdog(self):
        with self.condition:
            self.condition.notify_all()

    def prepare(self, case, deadline):
        self.calls.append("prepare")
        evidence = dict(identity=self.identity, image=IMAGE, config=CONFIG, platform=PLATFORM,
                        policy_digest=POLICY_DIGEST, limits=dict(LIMITS), effective_policy=POLICY,
                        independent=True, inert_waiting=True, trusted_runner=True, bounded_output=True,
                        watchdog=True, termination_available=True)
        if self.fault == "limits":
            evidence["limits"]["pids.max"] = "max"
        if self.fault == "identity":
            evidence["identity"] = ("wrong", 1, 2)
        if self.fault == "control":
            evidence["termination_available"] = False
        return self.identity, evidence

    def release(self, deadline):
        self.calls.append("release")
        if not self.watchdog_waiting.wait(1):
            raise EvidenceError("fake watchdog did not enter wait")
        self.released = True
        if self.fault == "blocked_release":
            self.sleep_until(deadline)
            if not self.termination_event.wait(1):
                raise EvidenceError("blocked release did not observe termination")
            raise EvidenceError("release blocked through deadline")
        if self.fault == "release":
            raise EvidenceError("release uncertain")

    def terminate(self, deadline, evidence):
        self.calls.append("terminate")
        evidence["send_started_ns"] = self.clock
        if self.fault == "missing_send":
            raise EvidenceError("send failed")
        # Transport delivery may take time after the independent wake.
        self.sleep_until(self.clock + 1000)
        evidence["request_sent_ns"] = self.clock
        self.sleep_until(self.clock + (CLEANUP_NS if self.fault == "late_response" else 1000))
        evidence["engine_response_ns"] = self.clock
        evidence["engine_response_status"] = 204
        self.killed = True
        self.termination_event.set()

    def observe(self, deadline):
        self.calls.append("observe")
        if self.fault in ("blocked_observe", "late_wake") and not self.killed:
            self.sleep_until(CASE_NS + (1 if self.fault == "late_wake" else 0))
            if not self.termination_event.wait(1):
                raise EvidenceError("blocked observation did not observe termination")
            raise EvidenceError("observation blocked through deadline")
        done = self.killed or (self.released and self.case == "P01" and self.fault != "timeout")
        out, err = EXPECTED_OUTPUT[self.case] if done and self.released else (b"", b"")
        if self.fault == "overflow" and self.released:
            out = b"x" * (OUTPUT_CAP + 1)
        empty = done and self.fault not in ("cleanup", "overflow")
        if self.fault == "missing_cgroup" and self.killed:
            raise EvidenceError("cgroup disappeared")
        return dict(identity=("wrong", 1, 2) if self.fault == "changed_cgroup" and self.killed else self.identity,
                    independent=True, time_ns=self.clock,
                    live_count=0 if empty else 2, populated=0 if empty else 1,
                    engine_running=not done, engine_exit=7 if self.fault == "exit" else 137 if self.killed else 0,
                    stdout=out, stderr=err, overflow=len(out) > OUTPUT_CAP, capture_complete=done)

    def finish_capture(self, deadline):
        self.calls.append("finish_capture")

    def close_host_handles(self):
        self.calls.append("close_host_handles")


class SyntheticTests(unittest.TestCase):
    def test_activation_is_unconditional(self):
        with self.assertRaisesRegex(EvidenceError, "PRE_EXEC_STOP"):
            run_live()
        with self.assertRaisesRegex(EvidenceError, "PRE_EXEC_STOP"):
            DockerBackend()

    def test_fixed_argv(self):
        for case in FIXTURES:
            argv = create_arguments(case)
            self.assertIn("--pull=never", argv)
            self.assertIn("--network=none", argv)
            self.assertIn("--memory-swap=64m", argv)
            self.assertIn(IMAGE, argv)
            self.assertTrue(argv[-1].endswith(FIXTURES[case]))

    def test_workflow_policy_matches_implementation(self):
        workflow = (Path(__file__).parents[2] / ".github/workflows/gatea-d2-ci-w1-preflight.yml").read_text(encoding="utf-8")
        design = json.loads(workflow.split("W1_PREFLIGHT_DESIGN: |\n", 1)[1].split("\n        #", 1)[0])
        self.assertEqual(design["policy"], POLICY)
        self.assertEqual(design["image"]["reference"], IMAGE)
        self.assertEqual(design["image"]["config_digest"], CONFIG)
        self.assertEqual(design["image"]["platform"], PLATFORM)
        for case, fixture in FIXTURES.items():
            self.assertEqual(design["cases"][case]["fixture"], fixture)
            self.assertEqual(design["cases"][case]["deadline_ms"] * 1_000_000, CASE_NS)
        self.assertEqual(design["cases"]["P02"]["cleanup_deadline_after_termination_ms"] * 1_000_000, CLEANUP_NS)

    def test_p01(self):
        backend = FakeBackend("P01")
        receipt = run_case(backend, "P01")
        self.assertEqual(backend.calls, ["prepare", "release", "observe", "observe", "finish_capture", "close_host_handles"])
        self.assertEqual(receipt["stdout"], output_receipt(b"P01 stdout\n"))
        self.assertEqual(receipt["stderr"], output_receipt(b"P01 stderr\n"))
        self.assertEqual(receipt["engine_exit"], 0)
        self.assertEqual(receipt["cleanup"]["populated"], 0)
        self.assertEqual(receipt["reason"], "activation and runner unverified")
        self.assertEqual(receipt["runtime"], "NOT_RUN")

    def test_p02(self):
        backend = FakeBackend("P02")
        receipt = run_case(backend, "P02")
        self.assertEqual(backend.calls.count("release"), 1)
        self.assertEqual(backend.calls.count("terminate"), 1)
        self.assertEqual(receipt["deadline_ns"], CASE_NS)
        self.assertEqual(receipt["termination_ns"], CASE_NS + 1000)
        self.assertEqual(receipt["termination"]["engine_response_ns"], CASE_NS + 2000)
        self.assertEqual(receipt["cleanup"]["identity"], backend.identity)
        self.assertEqual(receipt["engine_exit"], 137)
        self.assertEqual(receipt["reason"], "activation and runner unverified")

    def test_prelaunch_mismatch(self):
        for fault in ("identity", "limits", "control"):
            backend = FakeBackend("P01", fault)
            receipt = run_case(backend, "P01")
            self.assertEqual(receipt["result"], "PRE_EXEC_STOP")
            self.assertNotIn("release", backend.calls)
            self.assertEqual(backend.calls.count("terminate"), 1)

    def test_timeout(self):
        backend = FakeBackend("P01", "timeout")
        receipt = run_case(backend, "P01")
        self.assertEqual(receipt["reason"], "P01 deadline expired")
        self.assertGreaterEqual(receipt["termination_ns"], CASE_NS)
        self.assertEqual(backend.calls.count("terminate"), 1)

    def test_overflow_preserves_first_failure(self):
        backend = FakeBackend("P01", "overflow")
        receipt = run_case(backend, "P01")
        self.assertEqual(receipt["reason"], "output overflow")
        self.assertEqual(receipt["stdout"]["bytes"], OUTPUT_CAP)
        self.assertTrue(receipt["overflow"])
        self.assertIsNone(receipt["cleanup"])

    def test_unexpected_exit(self):
        receipt = run_case(FakeBackend("P01", "exit"), "P01")
        self.assertEqual(receipt["result"], "FAIL")
        self.assertEqual(receipt["reason"], "unexpected P01 engine exit")

    def test_missing_cleanup(self):
        receipt = run_case(FakeBackend("P02", "cleanup"), "P02")
        self.assertEqual(receipt["reason"], "independent same-cgroup cleanup missing")
        self.assertIsNone(receipt["cleanup"])
        self.assertEqual(receipt["runtime"], "NOT_RUN")

    def test_cgroup_disappearance_or_change_is_gap(self):
        for fault in ("missing_cgroup", "changed_cgroup"):
            backend = FakeBackend("P02", fault)
            receipt = run_case(backend, "P02")
            self.assertEqual(receipt["result"], "EVIDENCE_GAP")
            self.assertIsNone(receipt["cleanup"])
            self.assertEqual(backend.calls.count("terminate"), 1)

    def test_uncertain_release_is_postlaunch_gap(self):
        backend = FakeBackend("P01", "release")
        receipt = run_case(backend, "P01")
        self.assertEqual(receipt["result"], "EVIDENCE_GAP")
        self.assertEqual(receipt["reason"], "release uncertain")
        self.assertEqual(backend.calls.count("terminate"), 1)

    def test_blocked_release_and_observation(self):
        for fault in ("blocked_release", "blocked_observe"):
            with self.subTest(fault=fault):
                backend = FakeBackend("P02", fault)
                receipt = run_case(backend, "P02")
                self.assertEqual(receipt["termination"]["owner"], "watchdog")
                self.assertEqual(backend.calls.count("terminate"), 1)
                self.assertIn("blocked through deadline", receipt["reason"])
                self.assertEqual(receipt["result"], "EVIDENCE_GAP")

    def test_late_wake_is_gap(self):
        receipt = run_case(FakeBackend("P02", "late_wake"), "P02")
        self.assertGreater(receipt["watchdog_wake_ns"], receipt["deadline_ns"])
        self.assertEqual(receipt["reason"], "watchdog woke after deadline")

    def test_termination_arbitration_is_one_shot(self):
        backend = FakeBackend("P02")
        watchdog = DeadlineWatchdog(backend)
        contenders = threading.Barrier(2, timeout=1)
        original = watchdog.terminate_once

        def race(owner):
            contenders.wait()
            original(owner)

        # Make both independent paths reach the real arbitration point before
        # either may claim the request. No mocked supervisor state machine.
        watchdog.terminate_once = race
        watchdog.arm(CASE_NS)
        backend.sleep_until(CASE_NS)
        watchdog.terminate_once("main")
        self.assertTrue(watchdog.termination_done.wait(1))
        watchdog.stop()
        self.assertEqual(backend.calls.count("terminate"), 1)
        self.assertIn(watchdog.termination["owner"], ("main", "watchdog"))

    def test_missing_send_is_not_request_evidence(self):
        backend = FakeBackend("P02", "missing_send")
        receipt = run_case(backend, "P02")
        self.assertIsNone(receipt["termination_ns"])
        self.assertEqual(receipt["result"], "EVIDENCE_GAP")
        self.assertEqual(backend.calls.count("terminate"), 1)

    def test_late_engine_response_does_not_extend_cleanup_budget(self):
        backend = FakeBackend("P02", "late_response")
        receipt = run_case(backend, "P02")
        self.assertGreater(receipt["termination"]["engine_response_ns"], CASE_NS + CLEANUP_NS)
        self.assertIsNone(receipt["cleanup"])
        self.assertEqual(receipt["result"], "EVIDENCE_GAP")
        self.assertEqual(backend.calls.count("terminate"), 1)


if __name__ == "__main__":
    unittest.main()
