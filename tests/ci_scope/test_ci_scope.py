"""Deterministic offline CI routing, coverage and summary tests; no SDK execution."""
import base64
import collections
import copy
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import subprocess
from textwrap import dedent
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from urllib.error import HTTPError, URLError

spec = importlib.util.spec_from_file_location("ci_scope", Path(__file__).parents[2] / "tools/ci_scope.py")
scope = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scope)
BASE, HEAD = "a" * 40, "b" * 40
REPO, ROOT = "owner/repo", "repos/owner/repo/pulls/12"


class SelectorTests(unittest.TestCase):
    def test_c3_offline_exact_routes_and_renames(self):
        paths = {
            ".github/workflows/wfrac-c3-offline-build.yml",
            "firmware/wfrac_c3_offline_probe/CMakeLists.txt",
            "firmware/wfrac_c3_offline_probe/sdkconfig.defaults",
            "firmware/wfrac_c3_offline_probe/main/CMakeLists.txt",
            "firmware/wfrac_c3_offline_probe/main/witness.c",
            "firmware/wfrac_c3_offline_probe/README.md",
        }
        self.assertEqual(scope.C3_OFFLINE_PATHS, paths)
        off = dict.fromkeys(scope.SUITES, False)
        for path in paths:
            self.assertEqual(scope.classify([path]), off)
        self.assertEqual(scope.classify([*paths, "tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"]), off)
        for other, suite in (("firmware/wfrac_c3_offline_probe/extra.c", "compile"),
                             ("tests/espidf_dns_probe/x", "dns"),
                             ("tests/espidf_linux_probe/x", "callback"),
                             ("components/x", "compile"),
                             (".github/workflows/wfrac-c3-offline-build-extra.yml", None)):
            expected = {key: suite is None or key == suite for key in scope.SUITES}
            self.assertEqual(scope.classify([*paths, other]), expected)
            for exact in paths:
                for old, new in ((exact, other), (other, exact)):
                    changed = scope.changed_paths([dict(status="renamed", filename=new, previous_filename=old)])
                    self.assertEqual(scope.classify(changed), expected)

    def test_c3_framing_exact_routes_and_renames(self):
        paths = {
            ".github/workflows/wfrac-c3-http-framing-build.yml",
            "firmware/wfrac_c3_http_framing_probe/CMakeLists.txt",
            "firmware/wfrac_c3_http_framing_probe/sdkconfig.defaults",
            "firmware/wfrac_c3_http_framing_probe/main/CMakeLists.txt",
            "firmware/wfrac_c3_http_framing_probe/main/witness.c",
            "firmware/wfrac_c3_http_framing_probe/README.md",
        }
        self.assertEqual(scope.C3_FRAMING_PATHS, paths)
        off = dict.fromkeys(scope.SUITES, False)
        for path in paths:
            self.assertEqual(scope.classify([path]), off)
        self.assertEqual(scope.classify([*paths, "tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"]), off)
        for other, suite in (("firmware/wfrac_c3_http_framing_probe/extra.c", "compile"),
                             ("tests/espidf_dns_probe/x", "dns"),
                             ("tests/espidf_linux_probe/x", "callback"),
                             ("components/x", "compile"),
                             (".github/workflows/wfrac-c3-http-framing-build-extra.yml", None)):
            expected = {key: suite is None or key == suite for key in scope.SUITES}
            self.assertEqual(scope.classify([*paths, other]), expected)
            for exact in paths:
                for old, new in ((exact, other), (other, exact)):
                    changed = scope.changed_paths([dict(status="renamed", filename=new, previous_filename=old)])
                    self.assertEqual(scope.classify(changed), expected)

    W1_ROOT = "tests/espidf_http_client_w1/"
    W1_PATHS = (
        ".github/workflows/gatea-d2-ci-w1.yml",
        ".github/workflows/gatea-d2-ci-w1-preflight.yml",
        *("tests/espidf_http_client_w1/" + path for path in ("README.md", "CMakeLists.txt", "sdkconfig.defaults",
                                    "main/CMakeLists.txt", "main/witness.c", "supervise.py",
                                    "test_receipts.py", "subject-policy.json")),
    )

    def test_w1_exact_reservation(self):
        off = dict.fromkeys(scope.SUITES, False)
        self.assertEqual(scope.W1_RESERVED_PATHS, frozenset(self.W1_PATHS))
        self.assertEqual(scope.classify(self.W1_PATHS), off)
        for path in self.W1_PATHS:
            with self.subTest(path=path):
                self.assertEqual(scope.classify([path]), off)

    def test_w1_neighbors_and_suffixes_select_all(self):
        on = dict.fromkeys(scope.SUITES, True)
        for path in (*[name + ".bak" for name in self.W1_PATHS],
                     self.W1_ROOT + "main/runtime.c", self.W1_ROOT + "extra.py",
                     self.W1_ROOT.rstrip("/"), ".github/workflows/gatea-d2-ci-w1-extra.yml",
                     ".github/workflows/gatea-d2-ci-w1-preflight-extra.yml"):
            with self.subTest(path=path):
                self.assertEqual(scope.classify([path]), on)
                self.assertEqual(scope.classify([*self.W1_PATHS, path]), on)

    def test_w1_mixed_routes_and_rename_sources_preserve_union(self):
        routes = (("components/a/source.cpp", "compile"),
                  ("firmware/a/main.cpp", "compile"),
                  ("tests/espidf_probe/main/probe.c", "compile"),
                  ("tests/espidf_dns_probe/main/probe.c", "dns"),
                  ("tests/espidf_linux_probe/main/probe.c", "callback"),
                  (self.W1_ROOT + "main/unknown.c", None))
        for path, suite in routes:
            expected = {key: suite is None or key == suite for key in scope.SUITES}
            with self.subTest(path=path):
                self.assertEqual(scope.classify([*self.W1_PATHS, path]), expected)
                for reserved in self.W1_PATHS:
                    for old, new in ((path, reserved), (reserved, path)):
                        changed = scope.changed_paths([dict(status="renamed", filename=new,
                                                            previous_filename=old)])
                        self.assertEqual(scope.classify(changed), expected)
        self.assertEqual(scope.classify([*self.W1_PATHS, *[path for path, suite in routes if suite]]),
                         dict.fromkeys(scope.SUITES, True))

    CI1_ROOT = "tests/espidf_http_client_integration_gatea_d2/"
    CI1_PATHS = (
        CI1_ROOT + "README.md",
        CI1_ROOT + "main/integration.c",
        CI1_ROOT + "main/receipt_format.h",
        CI1_ROOT + "test_receipts.py",
        "tests/host/test_validate_contracts.py",
    )

    def test_ci0_and_exact_ci1_paths_are_offline(self):
        off = dict.fromkeys(scope.SUITES, False)
        self.assertEqual(scope.classify(["tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"]), off)
        self.assertEqual(scope.classify(self.CI1_PATHS), off)

    def test_ci1_neighbors_and_unknown_mixed_paths_select_all(self):
        on = dict.fromkeys(scope.SUITES, True)
        neighbors = [path + ".bak" for path in self.CI1_PATHS[:4]]
        neighbors.extend(self.CI1_ROOT + path for path in (
            "sdkconfig.defaults", "CMakeLists.txt", "main/CMakeLists.txt", "main/runtime.c",
        ))
        for path in neighbors:
            with self.subTest(path=path):
                self.assertEqual(scope.classify([path]), on)
                self.assertEqual(scope.classify([*self.CI1_PATHS, path]), on)

    def test_ci1_does_not_suppress_sdk_routes_or_rename_sources(self):
        for path, suite in (
            ("tests/espidf_dns_probe/main/probe.c", "dns"),
            ("tests/espidf_linux_probe/main/probe.c", "callback"),
            ("tests/espidf_probe/main/probe.c", "compile"),
            (self.CI1_ROOT + "main/unknown.c", None),
        ):
            with self.subTest(path=path):
                expected = {key: suite is None or key == suite for key in scope.SUITES}
                self.assertEqual(scope.classify([*self.CI1_PATHS, path]), expected)
                for old, new in ((path, self.CI1_PATHS[1]), (self.CI1_PATHS[1], path)):
                    changed = scope.changed_paths([
                        dict(status="renamed", filename=new, previous_filename=old),
                    ])
                    self.assertEqual(scope.classify(changed), expected)

    def test_path_scope_matrix(self):
        cases = {
            "dns-only": (["tests/espidf_dns_probe/main/x.cpp"], (1, 0, 0)),
            "a6-only": (["tests/espidf_linux_probe/sdkconfig.defaults"], (0, 1, 0)),
            "component": (["components/a/x.cpp"], (0, 0, 1)),
            "firmware": (["firmware/a/sdkconfig.defaults"], (0, 0, 1)),
            "a5": (["tests/espidf_probe/main/x.cpp"], (0, 0, 1)),
            "mixed": (["tests/espidf_dns_probe/a", "tests/espidf_linux_probe/b", "components/c"], (1, 1, 1)),
            "docs": (["docs/security.md", "README.md"], (0, 0, 0)),
            "coordination": (["TASKS.md", "BACKLOG.md", "evidence/inbox/a.md"], (0, 0, 0)),
            "host": (["tests/host/test_a.py", "tests/host_cpp/a.cpp", "tools/validate_contracts.py", "specs/a.json"], (0, 0, 0)),
            "routing": ([*scope.WORKFLOWS, "tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"], (0, 0, 0)),
            "unknown": (["new_runtime/a.cpp"], (1, 1, 1)),
            "security": ([".github/actions/security/action.yml"], (1, 1, 1)),
            "toolchain": (["CMakeLists.txt"], (1, 1, 1)),
            "union": (["README.md", "tests/espidf_dns_probe/a"], (1, 0, 0)),
        }
        for label, (paths, expected) in cases.items():
            with self.subTest(label=label):
                self.assertEqual(tuple(scope.classify(paths).values()), expected)

    def test_rename_old_path_and_deletion(self):
        for old, new in [("components/a.cpp", "docs/a.md"), ("docs/a.md", "components/a.cpp")]:
            paths = scope.changed_paths([dict(status="renamed", filename=new, previous_filename=old)])
            self.assertTrue(scope.classify(paths)["compile"])
        paths = scope.changed_paths([dict(status="removed", filename="tests/espidf_dns_probe/a")])
        self.assertTrue(scope.classify(paths)["dns"])

    def test_invalid_paths_and_records(self):
        for path in [None, "", "/abs", "a/../b", "a\\b", "a\nb", "a//b"]:
            with self.subTest(path=path), self.assertRaises(scope.ScopeError):
                scope.classify([path])
        for record in [{}, {"status": "other", "filename": "a"}, {"status": "renamed", "filename": "a"}]:
            with self.subTest(record=record), self.assertRaises(scope.ScopeError):
                scope.changed_paths([record])

    def test_pagination_complete_with_rename_on_second_page(self):
        first = [dict(filename=f"docs/{i}.md", status="modified") for i in range(100)]
        last = [dict(filename="docs/new.md", status="renamed", previous_filename="firmware/old.cpp")]
        calls = []
        def get(route):
            calls.append(route)
            return first if route.endswith("page=1") else last
        files = scope.collect_files(get, ROOT, {"changed_files": 101})
        self.assertEqual(len(calls), 2)
        self.assertTrue(scope.classify(scope.changed_paths(files))["compile"])

    def test_pagination_fail_closed(self):
        for total in [None, -1, True, 3000]:
            with self.subTest(total=total), self.assertRaises(scope.ScopeError):
                scope.collect_files(lambda _: [], ROOT, {"changed_files": total})
        for data in [[], {}, [dict(filename="a", status="modified")] * 2]:
            with self.subTest(data=data), self.assertRaises(scope.ScopeError):
                scope.collect_files(lambda _: data, ROOT, {"changed_files": 2})

    def test_api_errors(self):
        for error in [HTTPError("https://api.github.com", 403, "denied", {}, None), URLError("offline"),
                      TimeoutError(), json.JSONDecodeError("bad", "", 0)]:
            with self.subTest(error=type(error).__name__), patch.dict(scope.os.environ, GITHUB_TOKEN="test-only"), \
                    patch.object(scope, "urlopen", side_effect=error), self.assertRaises(scope.ScopeError):
                scope.fetch_json("repos/owner/repo/pulls/12")

    def test_protected_sdk_jobs_allow_only_gating_difference(self):
        before = "jobs:\n" + "".join(f"  {job}:\n    runs-on: ubuntu-latest\n    steps:\n      - run: build\n\n"
                                        for job in scope.SUITES.values())
        after = before
        for key, job in scope.SUITES.items():
            after = after.replace(f"  {job}:\n", f"  {job}:\n    needs: scope\n    if: " + "${{ needs.scope.outputs." + key + " == 'true' }}\n")
        self.assertEqual(scope.protected_workflow(before, scope.WORKFLOWS[0]), scope.protected_workflow(after, scope.WORKFLOWS[0]))
        self.assertNotEqual(scope.protected_workflow(before, scope.WORKFLOWS[0]),
                            scope.protected_workflow(after.replace("run: build", "run: skip"), scope.WORKFLOWS[0]))
        with self.assertRaises(scope.ScopeError):
            scope.protected_workflow("jobs: {}", scope.WORKFLOWS[0])

    def test_unreviewed_routing_guards_rejected(self):
        original = Path(scope.WORKFLOWS[0]).read_text()
        for altered in (original.replace("needs: scope", "needs: [scope]", 1),
                        original.replace("needs: scope", "needs: other", 1),
                        original.replace("needs.scope.outputs.dns == 'true'", "always()", 1),
                        original.replace("    needs: scope\n", "", 1)):
            with self.assertRaises(scope.ScopeError):
                scope.protected_workflow(altered, scope.WORKFLOWS[0], require_sdk_guards=True)

    def test_each_candidate_sdk_job_requires_exact_complete_guards(self):
        original = Path(scope.WORKFLOWS[0]).read_text().replace("\r\n", "\n")
        self.assertEqual(
            tuple(scope.classify(["tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"]).values()),
            (False, False, False),
        )
        scope.protected_workflow(original, scope.WORKFLOWS[0], require_sdk_guards=True)

        for key, job in scope.SUITES.items():
            expected_if = "    if: ${{ needs.scope.outputs." + key + " == 'true' }}\n"
            start = original.index("  " + job + ":\n")
            next_job = re.search(r"^  [\w-]+:\n", original[start + 1:], re.M)
            end = start + 1 + next_job.start() if next_job else len(original)
            block = original[start:end]

            mutations = {
                "both_missing": block.replace("    needs: scope\n", "", 1).replace(expected_if, "", 1),
                "needs_missing": block.replace("    needs: scope\n", "", 1),
                "if_missing": block.replace(expected_if, "", 1),
                "wrong_needs": block.replace("    needs: scope\n", "    needs: other\n", 1),
                "wrong_if": block.replace(expected_if, expected_if.replace("outputs." + key, "outputs.other"), 1),
                "duplicate_needs": block.replace("    needs: scope\n", "    needs: scope\n    needs: scope\n", 1),
                "duplicate_if": block.replace(expected_if, expected_if + expected_if, 1),
                "unsupported_if": block.replace(expected_if, "    if: always()\n", 1),
            }
            for label, altered_block in mutations.items():
                candidate = original[:start] + altered_block + original[end:]
                with self.subTest(job=job, mutation=label), self.assertRaises(scope.ScopeError):
                    scope.protected_workflow(candidate, scope.WORKFLOWS[0], require_sdk_guards=True)

    def test_local_ci_paths_and_rename_union(self):
        paths = [*scope.LOCAL_CI_FILES, "tests/local_ci/test_local_ci.py"]
        self.assertFalse(any(scope.classify(paths).values()))
        for path in (".env", "credentials.pem", "CMakeLists.txt", "tools/local_ci.py.bak"):
            self.assertTrue(all(scope.classify(paths + [path]).values()))
        changed = scope.changed_paths([dict(status="renamed", filename="tools/local_ci.py",
                                            previous_filename="firmware/build.cmake")])
        self.assertTrue(scope.classify(changed)["compile"])

    def test_mandatory_host_regression_commands(self):
        original = Path(scope.WORKFLOWS[1]).read_text()
        scope.host_regressions(original, required=True)
        for name, command in scope.HOST_REGRESSIONS.items():
            for altered in (original.replace(command, "echo skipped"),
                            original.replace("      - name: " + name + "\n        run: " + command + "\n", "")):
                with self.assertRaises(scope.ScopeError):
                    scope.host_regressions(altered, required=True)

    def test_protected_host_commands(self):
        before = host_workflow_fixture()
        self.assertEqual(scope.protected_workflow(before, scope.WORKFLOWS[1]),
                         scope.protected_workflow("# routing\n" + before, scope.WORKFLOWS[1]))
        self.assertNotEqual(scope.protected_workflow(before, scope.WORKFLOWS[1]),
                            scope.protected_workflow(before.replace("run: python tools/validate_contracts.py",
                                                                    "run: echo skipped"), scope.WORKFLOWS[1]))


def host_workflow_fixture():
    return """jobs:
  validate-contracts:
    runs-on: ubuntu-latest
    steps:
      - name: Run offline CI scope tests
        run: python -B -m unittest discover -s tests/ci_scope -p 'test_*.py'
      - name: Run offline Local CI tests
        run: python -B -m unittest discover -s tests/local_ci -p 'test_*.py'
      - name: Check Python syntax
        run: python -m py_compile tools/validate_contracts.py
      - name: Validate contract
        run: python tools/validate_contracts.py
      - name: Run host tests
        run: python -m unittest tests.host.test_validate_contracts
"""


class PortableHeaderWorkflowTests(unittest.TestCase):
    def setUp(self):
        self.before = host_workflow_fixture()
        self.step = scope.PORTABLE_HEADER_STEP
        self.anchor = scope.HOST_TEST_STEP_MARKER
        self.candidate = self.before.replace(self.anchor, self.step + self.anchor)

    def test_exact_portable_header_step_is_the_only_accepted_host_change(self):
        scope.require_protected_workflow_match(self.before, self.candidate, scope.WORKFLOWS[1])

    def test_header_step_command_tamper_is_rejected(self):
        altered = self.candidate.replace(
            "python -B tests/host_cpp/check_portable_headers.py", "python other-check.py")
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(self.before, altered, scope.WORKFLOWS[1])

    def test_header_step_omission_is_rejected(self):
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(self.before, self.before, scope.WORKFLOWS[1])

    def test_header_step_duplication_is_rejected(self):
        altered = self.before.replace(self.anchor, self.step + self.step + self.anchor)
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(self.before, altered, scope.WORKFLOWS[1])

    def test_moved_header_step_is_rejected(self):
        altered = self.candidate.replace(self.step, "", 1)
        syntax_marker = "      - name: Check Python syntax\n"
        altered = altered.replace(syntax_marker, self.step + syntax_marker)
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(self.before, altered, scope.WORKFLOWS[1])

    def test_original_host_regression_change_is_rejected(self):
        altered = self.candidate.replace(
            "python -B -m unittest discover -s tests/ci_scope -p 'test_*.py'",
            "echo skipped")
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(self.before, altered, scope.WORKFLOWS[1])

    def test_unrelated_host_step_is_rejected(self):
        unrelated = "      - name: Unexpected step\n        run: echo unexpected\n"
        altered = self.candidate.replace(self.anchor, unrelated + self.anchor)
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(self.before, altered, scope.WORKFLOWS[1])

    def test_sdk_guard_change_is_rejected(self):
        sdk = Path(scope.WORKFLOWS[0]).read_text(encoding="utf-8")
        altered = sdk.replace("needs: scope", "needs: other", 1)
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(sdk, altered, scope.WORKFLOWS[0])


class PortableBuildLinkWorkflowTests(unittest.TestCase):
    def setUp(self):
        self.header = scope.PORTABLE_HEADER_STEP
        self.step = scope.PORTABLE_BUILD_LINK_STEP
        self.anchor = scope.HOST_TEST_STEP_MARKER
        self.before = host_workflow_fixture().replace(self.anchor, self.header + self.anchor)
        self.candidate = self.before.replace(self.anchor, self.step + self.anchor)

    def assert_candidate_matches(self, candidate):
        scope.require_protected_workflow_match(
            self.before, candidate, scope.WORKFLOWS[1], required_host_steps=("header", "build"))

    def test_exact_portable_build_link_step_is_the_only_accepted_host_change(self):
        self.assert_candidate_matches(self.candidate)

    def test_build_link_command_tamper_is_rejected(self):
        altered = self.candidate.replace(
            "python -B tests/host_cpp/check_portable_build_link.py", "python other-build.py")
        with self.assertRaises(scope.ScopeError):
            self.assert_candidate_matches(altered)

    def test_build_link_step_omission_is_rejected(self):
        with self.assertRaises(scope.ScopeError):
            self.assert_candidate_matches(self.before)

    def test_build_link_step_duplication_is_rejected(self):
        altered = self.before.replace(self.anchor, self.step + self.step + self.anchor)
        with self.assertRaises(scope.ScopeError):
            self.assert_candidate_matches(altered)

    def test_build_link_step_moved_from_approved_position_is_rejected(self):
        altered = self.candidate.replace(self.step, "", 1)
        syntax_marker = "      - name: Check Python syntax\n"
        altered = altered.replace(syntax_marker, self.step + syntax_marker)
        with self.assertRaises(scope.ScopeError):
            self.assert_candidate_matches(altered)

    def test_header_step_removal_is_rejected(self):
        altered = self.candidate.replace(self.header, "", 1)
        with self.assertRaises(scope.ScopeError):
            self.assert_candidate_matches(altered)

    def test_original_host_regression_change_is_rejected(self):
        altered = self.candidate.replace(
            "python -B -m unittest discover -s tests/ci_scope -p 'test_*.py'", "echo skipped")
        with self.assertRaises(scope.ScopeError):
            self.assert_candidate_matches(altered)

    def test_unrelated_host_step_is_rejected(self):
        unrelated = "      - name: Unexpected step\n        run: echo unexpected\n"
        altered = self.candidate.replace(self.anchor, unrelated + self.anchor)
        with self.assertRaises(scope.ScopeError):
            self.assert_candidate_matches(altered)

    def test_sdk_guard_change_is_rejected(self):
        sdk = Path(scope.WORKFLOWS[0]).read_text(encoding="utf-8")
        altered = sdk.replace("needs: scope", "needs: other", 1)
        with self.assertRaises(scope.ScopeError):
            scope.require_protected_workflow_match(sdk, altered, scope.WORKFLOWS[0])


class EventTests(unittest.TestCase):
    def test_passive_inventory_pr_is_exact_and_preserves_full_matrix(self):
        path = ".github/workflows/gatea-d2-ci-b2-p0-inventory.yml"
        paths = [path, "tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"]
        event, _, _, get = self.fixtures(paths)
        self.assertEqual(scope.plan("pull_request", event, REPO, get),
                         dict(dns=False, callback=False, compile=False))
        self.assertTrue(all(scope.classify([path + ".bak"]).values()))
        self.assertEqual(scope.classify([path, "firmware/x"]), dict(dns=False, callback=False, compile=True))
        event, _, _, get = self.fixtures(paths, ["ci/full-matrix"])
        self.assertTrue(all(scope.plan("pull_request", event, REPO, get).values()))

    def test_rootless_probe_pr_preserves_sdk_routing(self):
        path = ".github/workflows/gatea-d2-ci-rootless-probe.yml"
        paths = [path, "tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"]
        event, _, _, get = self.fixtures(paths)
        off = dict(dns=False, callback=False, compile=False)
        self.assertEqual(scope.plan("pull_request", event, REPO, get), off)
        self.assertEqual(scope.classify([".github/workflows/gatea-d2-ci-preflight.yml"]), off)
        self.assertTrue(all(scope.classify([path + ".bak"]).values()))
        for key, changed in (("dns", "tests/espidf_dns_probe/a"),
                             ("callback", "tests/espidf_linux_probe/a"),
                             ("compile", "firmware/a")):
            with self.subTest(key=key):
                self.assertEqual(scope.classify([*paths, changed]),
                                 {name: key == name for name in off})
        event, _, _, get = self.fixtures(paths, ["ci/full-matrix"])
        self.assertTrue(all(scope.plan("pull_request", event, REPO, get).values()))
        self.assertTrue(all(scope.plan("workflow_dispatch", {"inputs": {"profile": "full"}}, REPO).values()))

    def test_dispatch_only_preflight_pr_does_not_select_sdk(self):
        path = ".github/workflows/gatea-d2-ci-preflight.yml"
        paths = [path, "tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"]
        event, _, calls, get = self.fixtures(paths)
        self.assertEqual(scope.plan("pull_request", event, REPO, get),
                         dict(dns=False, callback=False, compile=False))
        self.assertEqual(calls.count(ROOT), 2)
        self.assertTrue(all(scope.classify([path + ".bak"]).values()))
        for key, mixed_path in (("compile", "firmware/a"), ("callback", "tests/espidf_linux_probe/a"),
                                ("dns", "tests/espidf_dns_probe/a")):
            with self.subTest(key=key):
                self.assertEqual(scope.classify([path, mixed_path]),
                                 {name: name == key for name in scope.SUITES})

    def fixtures(self, paths, labels=()):
        pr = dict(number=12, head={"sha": HEAD}, base={"sha": BASE}, changed_files=len(paths),
                  labels=[{"name": name} for name in labels])
        event, calls = {"pull_request": copy.deepcopy(pr)}, []
        def get(route):
            calls.append(route)
            if route == ROOT:
                return copy.deepcopy(pr)
            if "/files?" in route:
                return [dict(filename=p, status="modified") for p in paths]
            if "/contents/" in route:
                path = route.split("/contents/")[1].split("?ref=")[0]
                return {"encoding": "base64", "content": base64.b64encode(Path(path).read_bytes()).decode()}
            if "/events?" in route:
                return [dict(event="labeled", label={"name": "ci/full-matrix"}, actor={"login": "reviewer"})]
            if "/permission" in route:
                return {"permission": "write"}
            self.fail("unexpected offline route " + route)
        return event, pr, calls, get

    def test_normal_dns_pr(self):
        event, _, calls, get = self.fixtures(["tests/espidf_dns_probe/a"])
        self.assertEqual(scope.plan("pull_request", event, REPO, get), dict(dns=True, callback=False, compile=False))
        self.assertEqual(calls.count(ROOT), 2)

    def test_actual_routing_only_pr_no_sdk(self):
        event, _, _, get = self.fixtures([*scope.WORKFLOWS, "tools/ci_scope.py", "tests/ci_scope/test_ci_scope.py"])
        self.assertFalse(any(scope.plan("pull_request", event, REPO, get).values()))

    def test_material_workflow_difference_stops(self):
        event, _, _, get = self.fixtures([scope.WORKFLOWS[0]])
        def altered(route):
            if "/contents/" in route:
                text = Path(scope.WORKFLOWS[0]).read_text().replace("espressif/idf:v6.0.2", "other-sdk")
                return {"encoding": "base64", "content": base64.b64encode(text.encode()).decode()}
            return get(route)
        with self.assertRaises(scope.ScopeError):
            scope.plan("pull_request", event, REPO, altered)

    def test_head_or_base_drift_stops(self):
        for side in ("head", "base"):
            event, pr, _, get = self.fixtures(["README.md"])
            pr[side]["sha"] = "c" * 40
            with self.subTest(side=side), self.assertRaises(scope.ScopeError):
                scope.plan("pull_request", event, REPO, get)

    def test_reviewer_full_label_and_unauthorized_or_missing_issuer(self):
        event, _, _, get = self.fixtures([".github/workflows/gatea-d2-ci-preflight.yml"], ["ci/full-matrix"])
        self.assertTrue(all(scope.plan("pull_request", event, REPO, get).values()))
        for bad in ("read", None):
            def denied(route):
                return {"permission": bad} if "/permission" in route else get(route)
            with self.subTest(permission=bad), self.assertRaises(scope.ScopeError):
                scope.plan("pull_request", event, REPO, denied)
        with self.assertRaises(scope.ScopeError):
            scope.plan("pull_request", event, REPO, lambda route: [] if "/events?" in route else get(route))

    def test_manual_full_requires_explicit_profile_and_supported_event(self):
        self.assertTrue(all(scope.plan("workflow_dispatch", {"inputs": {"profile": "full"}}, REPO).values()))
        for event_name, event in [("workflow_dispatch", {}), ("workflow_dispatch", {"inputs": {"profile": "typo"}}), ("push", {})]:
            with self.subTest(event=event), self.assertRaises(scope.ScopeError):
                scope.plan(event_name, event, REPO)

    def test_end_of_pagination_revision_drift_stops(self):
        event, pr, _, get = self.fixtures(["README.md"])
        reads = 0
        def changed(route):
            nonlocal reads
            if route == ROOT:
                reads += 1
                if reads == 2:
                    pr["head"]["sha"] = "c" * 40
            return get(route)
        with self.assertRaises(scope.ScopeError):
            scope.plan("pull_request", event, REPO, changed)

    def test_label_history_truncation_and_permission_api_failure_stop(self):
        event, _, _, get = self.fixtures(["README.md"], ["ci/full-matrix"])
        def truncated(route):
            return [{}] * 100 if "/events?" in route else get(route)
        with self.assertRaises(scope.ScopeError):
            scope.plan("pull_request", event, REPO, truncated)
        def unavailable(route):
            if "/permission" in route:
                raise scope.ScopeError("reviewer permission unavailable")
            return get(route)
        with self.assertRaises(scope.ScopeError):
            scope.plan("pull_request", event, REPO, unavailable)



class RootlessProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workflow = Path(__file__).parents[2] / scope.ROOTLESS_PROBE_WORKFLOW
        body = workflow.read_text(encoding="utf-8").split("<<'PY'\n", 1)[1].split("\n          PY\n", 1)[0]
        cls.probe = {"__name__": "rootless_probe_test"}
        exec(compile(dedent(body), str(workflow), "exec"), cls.probe)

    def test_receipt_classifier(self):
        names = self.probe["NAMESPACES"]
        parent = dict(uid=1001, gid=1002, namespaces={n: f"{n}:[1]" for n in names})
        status = {k: dict(status="OBSERVED_AVAILABLE", value=v) for k, v in
                  dict(Uid="0\t0\t0\t0", Gid="0\t0\t0\t0", CapEff="0000000000000001",
                       NoNewPrivs="0", Seccomp="2").items()}
        records = [
            dict(phase="namespace_ready", pid=1, namespaces={n: f"{n}:[2]" for n in names},
                 uid_map=[0, 1001, 1], gid_map=[0, 1002, 1], process=status,
                 fds=[[0, "null"], [1, "pipe"], [2, "pipe"]]),
            dict(phase="propagation_private"),
            dict(phase="scratch_mounted", filesystem="tmpfs", size_bytes=1048576,
                 options=["rw", "nosuid", "nodev", "noexec"]),
            dict(phase="local_proc", self_pid=1),
            dict(phase="network_metadata", interfaces=["lo"], ipv4_routes=0, ipv6_rows=1),
            dict(phase="probe_complete", scratch_unmounted=True),
        ]
        ok = dict(pid=17, launched=True, capture_complete=True, cleanup_verified=True,
                  elapsed_ms=20, raw_wait_status=0, exit_code=0, signal=None, reason=None,
                  termination="not_requested", descendants_reaped=[])
        good, blocked, gap = ("ROOTLESS_CAPABILITY_OBSERVED", "BLOCKED_WITH_COMPLETE_RECEIPT", "EVIDENCE_GAP")
        missing = copy.deepcopy(records)
        del missing[0]["fds"]
        mismatch = copy.deepcopy(records)
        mismatch[0]["uid_map"] = [0, 1002, 1]
        same_ns = copy.deepcopy(records)
        same_ns[0]["namespaces"]["net"] = parent["namespaces"]["net"]
        mount = [records[0], dict(phase="setup_failed", operation="--make-rprivate", returncode=32)]
        denied = dict(ok, exit_code=1, raw_wait_status=256)
        mount_exit = dict(ok, exit_code=20, raw_wait_status=5120)
        cases = [
            ("normal success", ok, records, b"", True, good),
            ("namespace denial", denied, [], b"unshare: unshare failed: Operation not permitted\n", True, blocked),
            ("mapping denial", denied, [], b"unshare: write failed /proc/self/uid_map: Permission denied\n", True, blocked),
            ("mount denial", mount_exit, mount, b"mount: /: permission denied.\n", True, blocked),
            ("exec denial", denied, [], b"unshare: failed to execute /usr/bin/python3: Permission denied\n", True, gap),
            ("ambiguous launcher denial", denied, [], b"unshare: setup: Permission denied\n", True, gap),
            ("wrong mount target", mount_exit, mount, b"mount: /other: permission denied.\n", True, gap),
            ("cleanup unconfirmed despite denial", dict(denied, cleanup_verified=False), [],
             b"unshare: unshare failed: Operation not permitted\n", True, gap),
            ("wait missing", dict(ok, raw_wait_status=None), records, b"", True, gap),
            ("wait inconsistent", dict(ok, raw_wait_status=256), records, b"", True, gap),
            ("host mount changed", ok, records, b"", False, gap),
            ("missing child field", ok, missing, b"", True, gap),
            ("inconsistent UID map", ok, mismatch, b"", True, gap),
            ("namespace matches parent", ok, same_ns, b"", True, gap),
            ("missing capture flag", {k: v for k, v in ok.items() if k != "capture_complete"}, records, b"", True, gap),
        ]
        for label, run, events, stderr, unchanged, expected in cases:
            with self.subTest(case=label):
                raw = b"".join(json.dumps(event).encode() + b"\n" for event in events)
                actual = self.probe["classify"](run, dict(stdout=raw, stderr=stderr), unchanged, parent, "/scratch")
                print(f"B1 classifier {label}: expected={expected} actual={actual}")
                self.assertEqual(actual, expected)

    def test_supervisor_process_boundary(self):
        for case in ("orphan", "timeout", "overflow", "signal_error", "no_reap", "exec_denied"):
            with self.subTest(case=case):
                self.check_supervisor(case)

    def test_version_query_stops_on_bounded_capture_failure(self):
        failure = dict(reason="overflow", cleanup_verified=True)
        supervisor = unittest.mock.Mock(return_value=(failure, dict(stdout=b"x" * 4096, stderr=b"")))
        with patch.dict(self.probe, dict(supervise=supervisor,
                                        shutil=SimpleNamespace(which=lambda *_a, **_kw: "/usr/bin/mount"))):
            with self.assertRaisesRegex(ValueError, "version capture or cleanup incomplete"):
                self.probe["tool"]("mount")
        supervisor.assert_called_once_with(["/usr/bin/mount", "--version"], b"", "/",
                                           budget=3, cleanup_budget=1, limit=4096)
        print("B1 version query: expected=stop on 4096-byte cap actual=stop on 4096-byte cap")

    def check_supervisor(self, case):
        clock = [0.0]
        signals = []
        waits = collections.deque()
        reads = collections.deque()
        events = []
        expected = case
        if case in ("orphan", "signal_error", "no_reap"):
            waits.extend([(17, 0), (0, 0)])
            expected = "surviving_descendant" if case != "signal_error" else "cleanup_error"
        if case == "overflow":
            reads.extend([b"abc", b"de"])
            events.extend(["stdout", "stderr"])
        if case not in ("signal_error", "no_reap", "exec_denied"):
            waits.append((23, 9) if case == "orphan" else (17, 9))

        class Selector:
            def __init__(self):
                self.keys = {}

            def __enter__(self):
                return self

            def __exit__(self, *_):
                pass

            def register(self, stream, _, name):
                self.keys[name] = SimpleNamespace(fileobj=stream, fd=stream.fileno(), data=name)

            def unregister(self, stream):
                del self.keys[stream.name]

            def get_map(self):
                return self.keys

            def select(self, remaining):
                if case == "timeout":
                    clock[0] += remaining
                    return []
                name = events.pop(0) if events else next(iter(self.keys))
                return [(self.keys[name], 0)]

        def waitpid(pid, flags):
            self.assertIn(pid, (17, -1))
            self.assertEqual(flags, 1)
            if waits:
                return waits.popleft()
            if case == "no_reap":
                return (0, 0)
            if case == "signal_error":
                raise PermissionError(1, "mock wait denial")
            raise ChildProcessError

        def killpg(pid, sig):
            self.assertEqual(pid, 17)
            if sig:
                signals.append(sig)
                if case == "signal_error":
                    raise PermissionError(1, "mock kill denial")
            elif case not in ("signal_error", "no_reap"):
                raise ProcessLookupError

        def read(fd, size):
            content = reads.popleft() if reads else b""
            self.assertLessEqual(len(content), size)
            return content

        def popen(*_args, **_options):
            if case == "exec_denied":
                raise PermissionError(13, "mock launcher denial")
            return proc

        streams = {name: SimpleNamespace(name=name, fileno=lambda fd=fd: fd, close=lambda: None)
                   for fd, name in enumerate(("stdin", "stdout", "stderr"))}
        proc = SimpleNamespace(pid=17, **streams)
        os_mock = SimpleNamespace(
            read=read, write=lambda fd, data: len(data), set_blocking=lambda *_: None,
            waitpid=waitpid, WNOHANG=1, killpg=killpg, waitstatus_to_exitcode=lambda s: -9 if s else 0,
            WIFEXITED=lambda s: s == 0, WIFSIGNALED=lambda s: s == 9,
            WEXITSTATUS=lambda _: 0, WTERMSIG=lambda _: 9,
        )
        def sleep(delay):
            clock[0] += delay
        with patch.dict(self.probe, dict(os=os_mock, selectors=SimpleNamespace(
                DefaultSelector=Selector, EVENT_WRITE=1, EVENT_READ=2),
                subprocess=SimpleNamespace(Popen=popen, PIPE=-1),
                signal=SimpleNamespace(SIGKILL=9), time=SimpleNamespace(monotonic=lambda: clock[0], sleep=sleep))):
            run, output = self.probe["supervise"](["mock"], b"x", "/scratch", limit=4)
        if case == "exec_denied":
            expected = "supervisor_error"
        print(f"B1 supervisor {case}: expected={expected} actual={run['reason']} "
              f"wait={run['raw_wait_status']} termination={run['termination']} "
              f"reaped={run['descendants_reaped']} cleanup={run['cleanup_verified']} "
              f"stdout={len(output['stdout'])} stderr={len(output['stderr'])}")
        self.assertEqual(run["reason"], expected)
        self.assertEqual(run["cleanup_verified"], case in ("orphan", "timeout", "overflow"))
        self.assertLessEqual(run["elapsed_ms"], 30000)
        parent = dict(uid=1001, gid=1002, namespaces={})
        self.assertEqual(self.probe["classify"](run, output, True, parent, "/scratch"), "EVIDENCE_GAP")
        if case == "orphan":
            self.assertEqual(run["raw_wait_status"], 0)
            self.assertEqual(run["descendants_reaped"], [[23, 9]])
            self.assertEqual(signals, [9])
        if case == "overflow":
            self.assertEqual(output, dict(stdout=b"abc", stderr=b"d"))
        if case == "exec_denied":
            self.assertFalse(run["launched"])
            self.assertEqual(run["errno"], 13)



class W1PreflightDraftTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = Path(__file__).parents[2] / ".github/workflows/gatea-d2-ci-w1-preflight.yml"
        cls.workflow = path.read_text(encoding="utf-8")
        match = re.search(r"(?ms)^          W1_PREFLIGHT_DESIGN: \|\n(.*?)^        #", cls.workflow)
        cls.design = json.loads(dedent(match.group(1)))

    def test_manual_only_inert_shape(self):
        self.assertIn("\non:\n  workflow_dispatch:\n\npermissions: {}\n", self.workflow)
        self.assertIn("    if: ${{ false }}\n    runs-on: ubuntu-24.04\n", self.workflow)
        self.assertEqual(re.findall(r"(?m)^  ([\w-]+):$", self.workflow),
                         ["workflow_dispatch", "preflight"])
        self.assertNotRegex(self.workflow, r"(?m)^\s*(uses|container|inputs):")
        self.assertEqual(self.workflow.split("        run: |\n")[1],
                         "          printf '%s\\n' 'PRE_EXEC_STOP: activation not admitted'\n          exit 1\n")
        self.assertEqual(self.design["activation"], dict(status="NOT_ADMITTED", reviewed_main_sha=None,
                         attempt_limit=1, trusted_trigger_required=True, run_attempt=1))

    def test_pinned_image_and_policy(self):
        image = self.design["image"]
        self.assertEqual(image["reference"], "docker.io/library/busybox@sha256:47e8a8e752c64dd4f9135800f970f5a666ad53e2d3fea8e2fba8eea4ebe6fb1a")
        self.assertEqual(image["config_digest"], "sha256:9b33facfe58c177d5196bb06716b5f753272a42b51f923e946122a56d4675fb2")
        self.assertEqual(image["platform"], "linux/amd64")
        policy = self.design["policy"]
        self.assertGreater(policy["uid"], 0)
        self.assertGreater(policy["gid"], 0)
        for key in ("no_new_privileges", "read_only_rootfs"):
            self.assertIs(policy[key], True)
        for key in ("privileged", "host_namespace_sharing", "daemon_socket", "credential_injection",
                    "network_capable_descriptors", "host_service_access"):
            self.assertIs(policy[key], False)
        self.assertEqual(policy["cap_drop"], ["ALL"])
        self.assertEqual(policy["host_binds"], [])
        self.assertEqual(policy["published_ports"], [])
        self.assertEqual(policy["network_mode"], "none")
        for key, expected in (("pids_max", 16), ("memory_max_bytes", 64 * 1024 * 1024),
                              ("memory_swap_max_bytes", 0), ("cpu_max", "25000 100000"),
                              ("stdout_max_bytes", 4096), ("stderr_max_bytes", 4096)):
            self.assertEqual(policy[key], expected)

    def test_fixed_fixtures_and_receipt_contract(self):
        cases = self.design["cases"]
        self.assertEqual(set(cases), {"P01", "P02"})
        self.assertEqual(bytes.fromhex(cases["P01"]["stdout_hex"]), b"P01 stdout\n")
        self.assertEqual(bytes.fromhex(cases["P01"]["stderr_hex"]), b"P01 stderr\n")
        self.assertEqual(cases["P01"]["expected_exit"], 0)
        self.assertEqual(cases["P02"]["deadline_ms"], 3000)
        self.assertEqual(cases["P02"]["cleanup_deadline_after_termination_ms"], 5000)
        self.assertIn("effective_cgroup_v2_limits", self.design["prelaunch_required"])
        self.assertIn("same_cgroup_identity_and_independent_populated_0_observation", self.design["receipt_required"])
        self.assertIn("engine_terminal_status_and_source", self.design["receipt_required"])
        self.assertEqual(self.design["classification"], dict(missing_prelaunch="PRE_EXEC_STOP",
                         missing_or_contradictory_postlaunch="EVIDENCE_GAP", overflow="EVIDENCE_GAP",
                         observed_violation="FAIL", runner_enforceability="UNKNOWN", runtime="NOT_RUN"))


class PassiveInventoryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workflow = Path(__file__).parents[2] / scope.PASSIVE_INVENTORY_WORKFLOW
        text = workflow.read_text(encoding="utf-8")
        cls.workflow = text
        body = text.split("<<'PY'\n", 1)[1].split("\n          PY\n", 1)[0]
        cls.probe = {"__name__": "passive_inventory_test"}
        exec(compile(dedent(body), str(workflow), "exec"), cls.probe)

    def test_dispatch_and_operations(self):
        header, body = self.workflow.split("          set -euo pipefail", 1)
        self.assertIn("\non:\n  workflow_dispatch:\n", header)
        self.assertNotRegex(header, r"(?m)^  (pull_request|push|schedule|workflow_run):")
        for literal in ("github.event_name == 'workflow_dispatch'", "github.ref == 'refs/heads/main'",
                        "github.run_attempt == '1'", "inputs.confirmation == 'WFRAC-PROD-P2-B2-P0'",
                        "permissions: {}", "runs-on: ubuntu-24.04", "timeout-minutes: 5"):
            self.assertIn(literal, header)
        self.assertEqual(self.probe["PACKAGE_COMMAND"][0], "/usr/bin/dpkg-query")
        self.assertEqual(self.probe["PACKAGE_COMMAND"][-2:], ("--", "sudo"))
        self.assertEqual(body.count("subprocess.Popen("), 1)
        self.assertNotRegex(body, r"\bos\.(system|exec\w+|fork|unshare|setns|setuid)\(")
        self.assertNotRegex(body, r"\b(socket|urllib|shutil)\.")
        self.assertEqual(set(self.probe["METADATA_PATHS"].values()),
                         {Path(p) for p in ("/usr/bin/sudo", "/etc/sudoers", "/etc/sudoers.d", "/etc/sudo.conf")})
        self.assertNotIn("cgroup.procs", self.probe["CGROUP_FIELDS"])
        self.assertNotIn("cgroup.kill", self.probe["CGROUP_FIELDS"])

    def test_confirmation_is_exact_before_any_evidence_work(self):
        self.assertIn("P0_CONFIRMATION: ${{ inputs.confirmation }}", self.workflow)
        self.assertEqual(self.workflow.count("inputs.confirmation"), 2)
        self.assertIn("if: ${{ success() && steps.evidence.outputs.root != '' }}", self.workflow)
        mock = unittest.mock.Mock
        for value in ("wfrac-prod-p2-b2-p0", "Wfrac-PROD-P2-B2-P0", " WFRAC-PROD-P2-B2-P0",
                      "WFRAC-PROD-P2-B2-P0 ", "", None):
            env = {} if value is None else {"P0_CONFIRMATION": value}
            clock, inventory, seal, scratch = (mock() for _ in range(4))
            with self.subTest(value=value), patch.dict(
                    self.probe, os=SimpleNamespace(environ=env), utc_now=clock,
                    collect_inventory=inventory, seal=seal, tempfile=SimpleNamespace(mkdtemp=scratch)):
                with self.assertRaisesRegex(SystemExit, "^P0 confirmation must match exactly$"):
                    self.probe["main"]()
                for operation in (clock, inventory, seal, scratch):
                    operation.assert_not_called()

        # Stop with a synthetic marker at the first post-confirmation operation.
        clock = mock(side_effect=RuntimeError("accepted confirmation"))
        with patch.dict(self.probe, os=SimpleNamespace(environ={"P0_CONFIRMATION": "WFRAC-PROD-P2-B2-P0"}),
                        utc_now=clock):
            with self.assertRaisesRegex(RuntimeError, "^accepted confirmation$"):
                self.probe["main"]()
            clock.assert_called_once_with()

    def test_package_and_sanitization(self):
        query = self.probe["sudo_package"]
        for raw, status in ((b"ii \t1.9.15p5-3ubuntu5\n", "OBSERVED_AVAILABLE"),
                            (b"hi \t1.0\n", "OBSERVED_AVAILABLE"),
                            (b"ri \t1.0\n", "OBSERVED_AVAILABLE"),
                            (b"pi \t1.0\n", "OBSERVED_AVAILABLE"),
                            (b"ui \t1.0\n", "OBSERVED_AVAILABLE"),
                            (b"rc \t1.0\n", "OBSERVED_ABSENT"),
                            (b"pn \t\n", "OBSERVED_ABSENT"),
                            (b"iU \t1.0\n", "UNKNOWN"),
                            (b"iW \t1.0\n", "UNKNOWN"),
                            (b"it \t1.0\n", "UNKNOWN"),
                            (b"iH \t1.0\n", "UNKNOWN"),
                            (b"iF \t1.0\n", "UNKNOWN"),
                            (b"hiR\t1.0\n", "UNKNOWN"),
                            (b"rcR\t1.0\n", "UNKNOWN"),
                            (b"xi \t1.0\n", "UNKNOWN"),
                            (b"ix \t1.0\n", "UNKNOWN"),
                            (b"iiX\t1.0\n", "UNKNOWN"),
                            (b"ii \tPRIVATE_TOKEN!abc\n", "UNKNOWN"),
                            (b"ii \t\n", "UNKNOWN")):
            with self.subTest(raw=raw):
                result = query(lambda: (0, raw))
                self.assertEqual(result["status"], status)
                self.assertNotIn("PRIVATE_TOKEN", repr(result))
        self.assertEqual(query(lambda: (1, b""))["status"], "UNKNOWN")
        for error, status in ((PermissionError(13, "secret"), "BLOCKED"),
                              (ValueError("overflow"), "UNKNOWN"),
                              (subprocess.TimeoutExpired(["mock"], 2), "BLOCKED")):
            def fail():
                raise error
            self.assertEqual(query(fail)["status"], status)

    def test_metadata_reader_fails_closed(self):
        for sample, status in (("42\n", "OBSERVED_AVAILABLE"), ("secret\n", "UNKNOWN"),
                               (FileNotFoundError(), "OBSERVED_ABSENT"),
                               (PermissionError(13, "secret"), "BLOCKED"),
                               (ValueError("oversize"), "UNKNOWN")):
            def mocked(*_args):
                if isinstance(sample, Exception):
                    raise sample
                return sample
            with self.subTest(sample=sample), patch.dict(self.probe, read_proc=mocked):
                result = self.probe["metadata"]("/synthetic", r"[0-9]+")
                self.assertEqual(result["status"], status)
                self.assertNotIn("secret", repr(result))

    def test_cgroup_scope_and_residual(self):
        mount = "1 0 0:1 / /sys/fs/cgroup rw - cgroup2 cgroup rw\n"
        for member, outcome in (("0::/runner/x\n", "OBSERVED_AVAILABLE"),
                                ("2:cpu,cpuacct:/legacy\n0::/runner/x\n", "OBSERVED_AVAILABLE"),
                                ("1:cpu:/runner\n", "OBSERVED_ABSENT"),
                                ("2:cpu,cpuacct:/legacy\n1:name=systemd:/\n", "OBSERVED_ABSENT"),
                                ("", "UNKNOWN"),
                                ("\n", "UNKNOWN"),
                                ("1:cpu:/runner", "UNKNOWN"),
                                ("garbage\n", "UNKNOWN"),
                                ("1:cpu:\n", "UNKNOWN"),
                                ("1::/runner\n", "UNKNOWN"),
                                ("0:cpu:/runner\n", "UNKNOWN"),
                                ("1:cpu:/runner\n1:memory:/other\n", "UNKNOWN"),
                                ("1:cpu:/runner\n2:cpu:/other\n", "UNKNOWN"),
                                ("1:cpu,cpu:/runner\n", "UNKNOWN"),
                                ("0::/runner/x\n1:cpu:\n", "UNKNOWN"),
                                ("0::/runner/../other\n", "UNKNOWN"),
                                ("0::/runner\n0::/other\n", "UNKNOWN")):
            paths = []
            def read(path, limit=256):
                if path == "/proc/self/cgroup":
                    return member
                if path == "/proc/self/mountinfo":
                    return mount
                paths.append(path)
                return "invalid"
            with self.subTest(member=member), patch.dict(self.probe, read_proc=read,
                    file_metadata=lambda _: {"status": "OBSERVED_AVAILABLE"}), patch.object(
                    type(Path()), "resolve", lambda path, **_: path):
                result = self.probe["own_cgroup"]()
                self.assertEqual(result["status"], outcome)
                if outcome == "OBSERVED_AVAILABLE":
                    self.assertEqual(set(paths), {Path("/sys/fs/cgroup/runner/x") / key
                                                  for key in self.probe["CGROUP_FIELDS"]})
                    self.assertEqual(result["delegation"]["status"], "UNKNOWN")
                    self.assertNotIn("/runner/x", repr(result))
                else:
                    self.assertFalse(paths)

    def test_manifest_binds_exact_bytes(self):
        payload = {}
        class MemoryPath:
            def __init__(self, name=""):
                self.name = name
            def __truediv__(self, name):
                return MemoryPath(name)
            def iterdir(self):
                return map(MemoryPath, payload)
            def is_symlink(self):
                return False
            def stat(self):
                return SimpleNamespace(st_size=len(payload[self.name]), st_mode=0o600)
            def read_bytes(self):
                return payload[self.name]
        with patch.dict(self.probe, write_atomic=lambda path, data: payload.update({path.name: data})):
            manifest_row, fixture_row = self.probe["seal"](MemoryPath(), {"attempt": "1"}, {"schema": 1})
        self.assertEqual(set(payload), {"manifest.json", "inventory.json", "fixture.bin"})
        self.assertEqual(payload["fixture.bin"], bytes.fromhex("50302d42000a0d0ae99baa80ff"))
        manifest = json.loads(payload["manifest.json"])
        self.assertEqual(manifest["identity"], {"attempt": "1"})
        self.assertEqual(manifest["schema"], 1)
        self.assertEqual(len(manifest["members"]), 2)
        self.assertIn(fixture_row, manifest["members"])
        for member in [manifest_row, *manifest["members"]]:
            data = payload[member["path"]]
            self.assertEqual(member["bytes"], len(data))
            self.assertEqual(member["sha256"], hashlib.sha256(data).hexdigest())


class SummaryTests(unittest.TestCase):
    def needs(self, selected):
        needs = {"scope": {"result": "success", "outputs": dict.fromkeys(scope.SUITES, str(selected).lower())}}
        needs.update({job: {"result": "success" if selected else "skipped"} for job in scope.SUITES.values()})
        return needs

    def test_selected_success_and_unselected_not_run(self):
        self.assertTrue(scope.summarize(self.needs(True))[0])
        good, report = scope.summarize(self.needs(False))
        self.assertTrue(good)
        self.assertEqual(report.count("; NOT_RUN"), 3)
        self.assertNotIn("; PASS", report)

    def test_selected_failure_cancel_skip_absent_fail_closed(self):
        for result in ["failure", "cancelled", "skipped", "absent"]:
            needs = self.needs(True)
            needs["compile"]["result"] = result
            with self.subTest(result=result):
                self.assertFalse(scope.summarize(needs)[0])

    def test_scope_failure_missing_outputs_and_unexpected_execution_fail(self):
        for mutate in [lambda n: n["scope"].update(result="failure"), lambda n: n["scope"]["outputs"].pop("dns"),
                       lambda n: n["compile"].update(result="success")]:
            needs = self.needs(False)
            mutate(needs)
            self.assertFalse(scope.summarize(needs)[0])

    def test_mixed_selection_and_missing_selected_job(self):
        needs = self.needs(False)
        needs["scope"]["outputs"]["dns"] = "true"
        needs["linux-dns"]["result"] = "success"
        self.assertTrue(scope.summarize(needs)[0])
        needs.pop("linux-dns")
        self.assertFalse(scope.summarize(needs)[0])


if __name__ == "__main__":
    unittest.main()
