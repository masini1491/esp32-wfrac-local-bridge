"""Offline evidence contract candidate. This module cannot launch a subject.

Inputs to these pure functions are assertions supplied by a future independently
trusted observer. Synthetic inputs cannot establish execution authority or PASS.
"""
import hashlib
import re
import unittest

IDENTITIES = ("runner", "image", "source_sha256", "sdk_revision", "elf_sha256",
              "config_sha256", "dependency_inventory_sha256", "inputs_sha256",
              "guard_sha256", "policy_sha256")
HASHES = {name for name in IDENTITIES if name.endswith("sha256")}
CONTROLS = ("same_policy_non_egress", "no_host_services", "no_network_fds",
            "no_secrets", "wall_limit_enforced", "resources_enforced", "tree_contained")


def admission(policy, observed, approvals, controls):
    """PRE_EXEC_STOP until distinct, independently verified bindings exist."""
    if not all(isinstance(x, dict) for x in (policy, observed, approvals, controls)):
        return "PRE_EXEC_STOP", "MALFORMED_INPUT"
    if policy.get("status") != "REVIEWED" or approvals.get("independent") is not True:
        return "PRE_EXEC_STOP", "POLICY_OR_INDEPENDENT_APPROVAL_MISSING"
    if approvals.get("launch") is not True or approvals.get("single_attempt") is not True:
        return "PRE_EXEC_STOP", "LAUNCH_APPROVAL_MISSING"
    if approvals.get("fresh") is not True or approvals.get("revoked") is not False:
        return "PRE_EXEC_STOP", "APPROVAL_STALE_OR_REVOKED"
    for name in IDENTITIES:
        value = policy.get(name)
        if not isinstance(value, str) or not value.strip() or observed.get(name) != value:
            return "PRE_EXEC_STOP", "IDENTITY_MISMATCH:" + name
        if name in HASHES and not re.fullmatch(r"[0-9a-f]{64}", value):
            return "PRE_EXEC_STOP", "INVALID_HASH:" + name
    if not re.fullmatch(r"[0-9a-f]{40}", policy["sdk_revision"]):
        return "PRE_EXEC_STOP", "INVALID_SDK_REVISION"
    if type(policy.get("attempt_limit")) is not int or policy["attempt_limit"] != 1:
        return "PRE_EXEC_STOP", "INVALID_ATTEMPT_LIMIT"
    if type(policy.get("wall_ms")) is not int or policy["wall_ms"] <= 0:
        return "PRE_EXEC_STOP", "INVALID_WALL_LIMIT"
    limits = policy.get("resource_limits")
    if not isinstance(limits, dict) or not limits or any(
            not isinstance(k, str) or not k or type(v) is not int or v <= 0 for k, v in limits.items()):
        return "PRE_EXEC_STOP", "INVALID_RESOURCE_LIMITS"
    if controls.get("independent") is not True or controls.get("guard_sha256") != policy["guard_sha256"]:
        return "PRE_EXEC_STOP", "CONTROL_SOURCE_OR_GUARD_MISMATCH"
    if controls.get("policy_sha256") != policy["policy_sha256"]:
        return "PRE_EXEC_STOP", "CONTROL_POLICY_MISMATCH"
    for name in CONTROLS:
        if controls.get(name) is not True:
            return "PRE_EXEC_STOP", "CONTROL_MISSING_OR_FALSE:" + name
    # Even a complete synthetic input is not an authorization to launch.
    return "PRE_EXEC_STOP", "STAGE_LAUNCH_NOT_ADMITTED"


def check_receipt(policy, expected_identity, receipt, stdout, stderr, prior=None):
    """Return the first failure. Never promote subject evidence to runtime PASS."""
    if prior in ("FAIL", "EVIDENCE_GAP"):
        return prior
    if not isinstance(policy, dict) or not isinstance(expected_identity, dict) or not isinstance(receipt, dict):
        return "EVIDENCE_GAP"
    if receipt.get("independent") is not True or receipt.get("identity") != expected_identity:
        return "EVIDENCE_GAP"
    if not expected_identity or any(expected_identity.get(k) != policy.get(k) or not policy.get(k)
                                    for k in IDENTITIES):
        return "EVIDENCE_GAP"
    if receipt.get("observed_violation") is True:
        return "FAIL"
    if receipt.get("observed_violation") is not False:
        return "EVIDENCE_GAP"
    for name, raw in (("stdout", stdout), ("stderr", stderr)):
        item = receipt.get(name)
        if not isinstance(raw, bytes) or not isinstance(item, dict) or set(item) != {"bytes", "sha256"}:
            return "EVIDENCE_GAP"
        if type(item["bytes"]) is not int or item["bytes"] != len(raw):
            return "EVIDENCE_GAP"
        if item["sha256"] != hashlib.sha256(raw).hexdigest():
            return "EVIDENCE_GAP"
    wait = receipt.get("wait")
    if not isinstance(wait, dict) or set(wait) != {"raw_status", "exit_code", "signal"}:
        return "EVIDENCE_GAP"
    raw_status, exit_code, signal = wait["raw_status"], wait["exit_code"], wait["signal"]
    if type(raw_status) is not int or raw_status < 0 or type(exit_code) is not int or signal is not None:
        return "EVIDENCE_GAP"
    if not 0 <= exit_code <= 255 or raw_status != exit_code << 8:
        return "EVIDENCE_GAP"
    if exit_code != 0:
        return "FAIL"
    if receipt.get("cleanup_independent") is not True or receipt.get("tree_empty") is not True:
        return "EVIDENCE_GAP"
    elapsed = receipt.get("elapsed_ms")
    if type(elapsed) is not int or elapsed < 0 or type(policy.get("wall_ms")) is not int:
        return "EVIDENCE_GAP"
    if elapsed > policy["wall_ms"]:
        return "FAIL"
    # Subject verdicts and supervisor evidence are separate; runtime remains unproven.
    return "EVIDENCE_GAP"


class SyntheticTests(unittest.TestCase):
    def setUp(self):
        self.policy = {k: "a" * 64 if k in HASHES else "b" * 40 if k == "sdk_revision" else "fixture"
                       for k in IDENTITIES}
        self.policy.update(status="REVIEWED", attempt_limit=1, wall_ms=100, resource_limits={"memory": 1})
        self.identity = {k: self.policy[k] for k in IDENTITIES}
        self.approval = dict(independent=True, launch=True, single_attempt=True, fresh=True, revoked=False)
        self.controls = dict.fromkeys(CONTROLS, True)
        self.controls.update(independent=True, guard_sha256=self.policy["guard_sha256"],
                             policy_sha256=self.policy["policy_sha256"])
        digest = hashlib.sha256(b"").hexdigest()
        self.receipt = dict(independent=True, identity=self.identity, observed_violation=False,
                            stdout=dict(bytes=0, sha256=digest), stderr=dict(bytes=0, sha256=digest),
                            wait=dict(raw_status=0, exit_code=0, signal=None),
                            cleanup_independent=True, tree_empty=True, elapsed_ms=1)

    def test_default_and_even_synthetic_complete_are_denied(self):
        self.assertEqual(admission({}, {}, {}, {}), ("PRE_EXEC_STOP", "POLICY_OR_INDEPENDENT_APPROVAL_MISSING"))
        self.assertEqual(admission(self.policy, self.identity, self.approval, self.controls),
                         ("PRE_EXEC_STOP", "STAGE_LAUNCH_NOT_ADMITTED"))

    def test_mismatch_and_missing_control_are_denied(self):
        for key in IDENTITIES:
            observed = dict(self.identity, **{key: "different"})
            self.assertEqual(admission(self.policy, observed, self.approval, self.controls),
                             ("PRE_EXEC_STOP", "IDENTITY_MISMATCH:" + key))
        for key in CONTROLS:
            for controls in (dict(self.controls, **{key: False}),
                             {k: v for k, v in self.controls.items() if k != key}):
                self.assertEqual(admission(self.policy, self.identity, self.approval, controls),
                                 ("PRE_EXEC_STOP", "CONTROL_MISSING_OR_FALSE:" + key))

    def test_missing_contradictory_and_tampered_receipts(self):
        for changes in (dict(wait=None), dict(wait=dict(raw_status=0, exit_code=1, signal=None)),
                        dict(tree_empty=False), dict(cleanup_independent=False), dict(identity={}),
                        dict(stdout=dict(bytes=1, sha256="0" * 64)), dict(elapsed_ms=None)):
            self.assertEqual(check_receipt(self.policy, self.identity, dict(self.receipt, **changes), b"", b""),
                             "EVIDENCE_GAP")
        self.assertEqual(check_receipt(self.policy, self.identity, self.receipt, b"tampered", b""), "EVIDENCE_GAP")

    def test_first_failure_is_preserved(self):
        for prior in ("FAIL", "EVIDENCE_GAP"):
            self.assertEqual(check_receipt(self.policy, self.identity, self.receipt, b"", b"", prior), prior)
        self.assertEqual(check_receipt(self.policy, self.identity,
                         dict(self.receipt, observed_violation=True), b"", b""), "FAIL")
        self.assertEqual(check_receipt(self.policy, self.identity, self.receipt, b"", b""), "EVIDENCE_GAP")

    def test_violation_requires_independent_matching_identity(self):
        violation = dict(self.receipt, observed_violation=True)
        missing_source = {k: v for k, v in violation.items() if k != "independent"}
        wrong_receipt_identity = dict(violation, identity={})
        wrong_expected_identity = dict(self.identity, runner="other")
        for receipt, expected in ((missing_source, self.identity),
                                  (wrong_receipt_identity, self.identity),
                                  (dict(violation, identity=wrong_expected_identity), wrong_expected_identity)):
            self.assertEqual(check_receipt(self.policy, expected, receipt, b"", b""), "EVIDENCE_GAP")
        self.assertEqual(check_receipt(self.policy, self.identity, violation, b"", b""), "FAIL")


if __name__ == "__main__":
    unittest.main()
