"""Offline receipt validation and tests using the fixture's C formatter."""

import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


MAX_RECEIPT_BYTES = 64 * 1024
PAIRS = {(scheme, witness) for scheme in range(2) for witness in range(3)}
ORACLE_FIELDS = {
    "first_close_ordinal", "first_close_return", "explicit_close_return", "cleanup_return"
}
CASE_FIELDS = ORACLE_FIELDS | {"scheme", "witness", "result", "quiescence"}


def unique_object(items):
    result = {}
    for key, value in items:
        if key in result:
            raise ValueError("duplicate key")
        result[key] = value
    return result


def verify_receipt(raw):
    """Accept complete passing output only. Process and isolation proof are separate."""
    if len(raw) > MAX_RECEIPT_BYTES or b"\r" in raw or not raw.endswith(b"\n"):
        raise ValueError("receipt size or final LF")
    lines = raw[:-1].split(b"\n")
    if len(lines) != 7:
        raise ValueError("expected six cases and one summary")
    rows = [json.loads(line.decode("ascii"), object_pairs_hook=unique_object) for line in lines]
    seen = set()
    for row in rows[:-1]:
        if type(row) is not dict or row.keys() != CASE_FIELDS:
            raise ValueError("case fields")
        if any(type(row[key]) is not int for key in ORACLE_FIELDS | {"scheme", "witness"}):
            raise ValueError("case integer fields or unavailable oracle")
        pair = row["scheme"], row["witness"]
        if pair not in PAIRS or pair in seen:
            raise ValueError("invalid or duplicate case pair")
        seen.add(pair)
        if row["result"] != "PASS" or row["quiescence"] != "UNPROVEN":
            raise ValueError("case verdict or quiescence")
        kind = row["witness"]
        if (row["first_close_ordinal"] != 1
                or row["first_close_return"] != (0 if kind == 0 else -1)
                or (kind == 0 and row["explicit_close_return"] != 0)
                or (kind in (0, 2) and row["cleanup_return"] != 0)):
            raise ValueError("oracle inconsistent with case")
    summary = rows[-1]
    if (type(summary) is not dict or summary != {"total": 6, "passed": 6, "failed": 0}
            or any(type(value) is not int for value in summary.values())):
        raise ValueError("summary")


# No SDK dependencies or substituted SDK functions. Only receipt_format.h is compiled.
DRIVER = r"""
#include "receipt_format.h"
#include <string.h>

int main(int argc, char **argv)
{
    bool early = argc == 2 && strcmp(argv[1], "early") == 0;
    bool partial = argc == 2 && strcmp(argv[1], "partial") == 0;
    for (unsigned s = 0; s < 2; ++s) {
        for (unsigned w = 0; w < 3; ++w) {
            int close_result = (int)(10 * s + w);
            receipt_oracle_t oracle = {1, w == 0 ? 0 : -1, w == 0 ? 0 : close_result,
                                       w == 1 ? -close_result : 0};
            bool unavailable = early && s == 1 && w == 1;
            if (partial && s == 1 && w == 1) {
                oracle.first_close_ordinal = 0;
            }
            receipt_case(stdout, s, w, !unavailable, unavailable ? NULL : &oracle);
        }
    }
    receipt_summary(stdout, early || partial ? 5 : 6);
    return 0;
}
"""


class ReceiptTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        source = Path(scratch.name) / "format_probe.c"
        binary = source.with_suffix(".exe" if os.name == "nt" else "")
        source.write_text(DRIVER, encoding="ascii")
        subprocess.run([os.environ.get("CC", "gcc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I", str(Path(__file__).resolve().parent / "main"),
                        str(source), "-o", str(binary)], check=True, timeout=30)
        cls.raw = cls.format_receipts(binary)
        cls.early = cls.format_receipts(binary, "early")
        cls.partial = cls.format_receipts(binary, "partial")

    @staticmethod
    def format_receipts(binary, *args):
        # Windows C stdio uses CRLF in text mode. The receipt contract uses LF.
        data = subprocess.check_output([str(binary), *args], timeout=5)
        return data.replace(b"\r\n", b"\n") if os.name == "nt" else data

    def test_shared_formatter_and_oracle_correlation(self):
        verify_receipt(self.raw)
        for line in self.raw.splitlines()[:-1]:
            row = json.loads(line)
            scheme, kind = row["scheme"], row["witness"]
            self.assertEqual(row["explicit_close_return"], 10 * scheme + kind if kind else 0)
            self.assertEqual(row["cleanup_return"], -(10 * scheme + kind) if kind == 1 else 0)

    def test_early_failure_has_null_oracle_and_fails_verification(self):
        row = json.loads(self.early.splitlines()[4])
        self.assertEqual((row["scheme"], row["witness"], row["result"]), (1, 1, "FAIL"))
        self.assertTrue(all(row[key] is None for key in ORACLE_FIELDS))
        self.assertEqual(json.loads(self.early.splitlines()[-1]), {"total": 6, "passed": 5, "failed": 1})
        with self.assertRaises(ValueError):
            verify_receipt(self.early)

    def test_invalid_record_streams(self):
        lines = self.raw.splitlines(keepends=True)
        legacy = b"".join(b'{"phase":"oracle","kind":0}\n' + line for line in lines[:-1]) + lines[-1]
        invalid = {
            "legacy 13 rows": legacy,
            "missing case": b"".join(lines[1:]),
            "extra case": lines[0] + self.raw,
            "duplicate pair": lines[1] + b"".join(lines[1:]),
            "blank row": b"\n" + b"".join(lines[1:]),
            "summary not last": lines[-1] + b"".join(lines[:-1]),
            "missing final LF": self.raw[:-1],
            "CRLF instead of LF": self.raw.replace(b"\n", b"\r\n"),
            "malformed JSON": b"{\n" + b"".join(lines[1:]),
            "ambiguous objects": b"{} " + self.raw,
            "duplicate key": b'{"scheme":0,' + self.raw[1:],
            "duplicate summary key": b"".join(lines[:-1]) +
                b'{"total":6,"passed":6,"failed":0,"failed":0}\n',
            "oversize": b" " * MAX_RECEIPT_BYTES + self.raw,
        }
        for label, raw in invalid.items():
            with self.subTest(label=label), self.assertRaises(ValueError):
                verify_receipt(raw)

    def test_invalid_case_and_summary_fields(self):
        valid_rows = [json.loads(line) for line in self.raw.splitlines()]
        changes = (
            (0, "scheme", 2), (0, "witness", -1), (0, "scheme", False),
            (0, "witness", "0"), (0, "extra", 1), (0, "result", "FAIL"),
            (0, "quiescence", "PROVEN"), (0, "first_close_ordinal", 0),
            (0, "first_close_return", -1), (1, "first_close_return", 0),
            (0, "explicit_close_return", -1), (2, "cleanup_return", -1),
            (0, "first_close_ordinal", True), (0, "first_close_return", 0.0),
            (0, "explicit_close_return", None), (6, "passed", 5),
            (6, "failed", False), (6, "total", 6.0), (6, "extra", "PASS"),
        )
        for index, key, value in changes:
            with self.subTest(index=index, key=key, value=value), self.assertRaises(ValueError):
                rows = [row.copy() for row in valid_rows]
                rows[index][key] = value
                verify_receipt(self.encode(rows))
        for index in (0, 6):
            for key in valid_rows[index]:
                with self.subTest(missing=key), self.assertRaises(ValueError):
                    rows = [row.copy() for row in valid_rows]
                    del rows[index][key]
                    verify_receipt(self.encode(rows))

    def test_missing_first_close_preserves_observed_api_returns(self):
        row = json.loads(self.partial.splitlines()[4])
        self.assertEqual((row["scheme"], row["witness"], row["result"]), (1, 1, "FAIL"))
        self.assertIsNone(row["first_close_ordinal"])
        self.assertIsNone(row["first_close_return"])
        self.assertEqual((row["explicit_close_return"], row["cleanup_return"]), (11, -11))
        with self.assertRaises(ValueError):
            verify_receipt(self.partial)

    @staticmethod
    def encode(rows):
        return "".join(json.dumps(row) + "\n" for row in rows).encode("ascii")


if __name__ == "__main__":
    unittest.main()
