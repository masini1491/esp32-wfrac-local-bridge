"""Offline checks of W1 subject receipts; no subject or SDK execution."""
import json
import unittest


CASES = {f"W{i:02}" for i in range(1, 6)}
FIELDS = set("connects writes reads parsed expired late_read_index io_after_expiry denied closes "
             "first_close cleanup destroys retired published publish_count sentinel normal clock_ok "
             "fills full_queue post_timeouts post_wait_ms transport_wait_ms early_blocked "
             "old_before_fence disconnects generation_at_fence reuse_allowed generation "
             "posts_queued pending_before_fence".split())
FLAGS = set("parsed expired retired published sentinel normal clock_ok full_queue early_blocked reuse_allowed".split())


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate JSON key")
        result[key] = value
    return result


def validate(raw):
    """Check subject observations only. Future supervisor evidence is independent."""
    if not isinstance(raw, bytes) or len(raw) > 65536 or not raw.endswith(b"\n"):
        raise ValueError("invalid receipt framing")
    rows = raw.splitlines()
    if len(rows) != 10:
        raise ValueError("expected five verdicts and five observations")
    records = {}
    for line in rows:
        if not line.startswith(b"W1_RECEIPT "):
            raise ValueError("invalid receipt prefix")
        row = json.loads(line[len(b"W1_RECEIPT "):], object_pairs_hook=unique_object)
        if not isinstance(row, dict) or row.get("case") not in CASES:
            raise ValueError("invalid case")
        kind = row.get("type")
        key = (row["case"], kind)
        if kind not in ("verdict", "observation") or key in records:
            raise ValueError("invalid/duplicate record")
        if kind == "verdict":
            if set(row) != {"case", "type", "result"} or row["result"] != "PASS":
                raise ValueError("non-passing or ambiguous verdict")
        else:
            if set(row) != FIELDS | {"case", "type"}:
                raise ValueError("missing or unexpected observation")
            if any(type(row[k]) is not int or not -1 <= row[k] <= 100000 for k in FIELDS):
                raise ValueError("invalid observation type or range")
            if any(row[k] not in (0, 1) for k in FLAGS):
                raise ValueError("invalid flag")
        records[key] = row
    for case in CASES:
        if (case, "verdict") not in records or (case, "observation") not in records:
            raise ValueError("missing case evidence")
        o = records[case, "observation"]
        expected = dict(connects=1, writes=1, reads=2, parsed=1, closes=1, clock_ok=1,
                        cleanup=0, denied=0, io_after_expiry=0,
                        first_close=-1 if case == "W04" else 0,
                        destroys=0 if case == "W04" else 1,
                        expired=int(case == "W02"), late_read_index=2 if case == "W02" else 0,
                        published=int(case in ("W01", "W05")),
                        publish_count=int(case in ("W01", "W05")),
                        normal=int(case in ("W01", "W05")),
                        sentinel=int(case not in ("W01", "W05")),
                        retired=int(case in ("W01", "W02", "W05")),
                        early_blocked=int(case == "W05"), reuse_allowed=int(case == "W05"),
                        generation=2 if case == "W05" else 1, generation_at_fence=1)
        if any(o[k] != v for k, v in expected.items()):
            raise ValueError("inconsistent case observation: " + case)
        if case == "W03":
            if not (o["fills"] == 32 and o["full_queue"] == 1 and o["post_timeouts"] > 0
                    and o["post_wait_ms"] >= 40 and 0 <= o["transport_wait_ms"] < 40
                    and o["disconnects"] == o["old_before_fence"] == o["posts_queued"] == o["pending_before_fence"] == 0):
                raise ValueError("missing W03 real queue/post observation")
        elif not (o["fills"] == o["full_queue"] == o["post_timeouts"] == o["post_wait_ms"] == 0
                  and o["disconnects"] == 1 and o["old_before_fence"] > 0
                  and o["old_before_fence"] == o["posts_queued"] == o["pending_before_fence"]):
            raise ValueError("missing old-event fence or unexpected queue pressure")
    return True


def synthetic():
    rows = []
    for case in sorted(CASES):
        good = case in ("W01", "W05")
        o = dict.fromkeys(FIELDS, 0)
        o.update(connects=1, writes=1, reads=2, parsed=1, closes=1, clock_ok=1,
                 destroys=0 if case == "W04" else 1, first_close=-1 if case == "W04" else 0,
                 retired=int(case in ("W01", "W02", "W05")), published=int(good),
                 publish_count=int(good), normal=int(good), sentinel=int(not good),
                 expired=int(case == "W02"), late_read_index=2 if case == "W02" else 0,
                 fills=32 if case == "W03" else 0, full_queue=int(case == "W03"),
                 post_timeouts=8 if case == "W03" else 0, post_wait_ms=400 if case == "W03" else 0,
                 early_blocked=int(case == "W05"), reuse_allowed=int(case == "W05"),
                 generation=2 if case == "W05" else 1, generation_at_fence=1,
                 old_before_fence=0 if case == "W03" else 8, disconnects=int(case != "W03"),
                 posts_queued=0 if case == "W03" else 8, pending_before_fence=0 if case == "W03" else 8)
        rows.extend([dict(type="verdict", case=case, result="PASS"),
                     dict(type="observation", case=case, **o)])
    return rows


def encode(rows):
    return b"".join(b"W1_RECEIPT " + json.dumps(row).encode("ascii") + b"\n" for row in rows)


class ReceiptTests(unittest.TestCase):
    def test_complete(self):
        self.assertTrue(validate(encode(synthetic())))

    def test_wrong_missing_duplicate(self):
        for mutation in (lambda rows: rows.pop(), lambda rows: rows.append(rows[0]),
                         lambda rows: rows[0].update(case="W06"),
                         lambda rows: rows.__setitem__(2, rows[0]),
                         lambda rows: rows[0].update(result="EVIDENCE_GAP")):
            rows = synthetic()
            mutation(rows)
            with self.assertRaises(ValueError):
                validate(encode(rows))

    def test_missing_required_observations(self):
        for index, field in ((5, "full_queue"), (5, "post_wait_ms"), (9, "old_before_fence"),
                             (9, "generation_at_fence")):
            rows = synthetic()
            del rows[index][field]
            with self.assertRaises(ValueError):
                validate(encode(rows))

    def test_inconsistent_observations(self):
        for index, field, value in ((1, "retired", 0), (3, "published", 1), (3, "denied", 1),
                                    (5, "post_wait_ms", 0), (5, "transport_wait_ms", 100),
                                    (5, "full_queue", 0), (7, "first_close", 0),
                                    (7, "retired", 1), (9, "early_blocked", 0),
                                    (9, "old_before_fence", 0), (9, "generation_at_fence", 2),
                                    (9, "generation", 1), (1, "parsed", True)):
            rows = synthetic()
            rows[index][field] = value
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                validate(encode(rows))

    def test_ambiguous_framing(self):
        raw = encode(synthetic())
        for altered in (raw[:-1], raw.replace(b'"result": "PASS"', b'"result":"FAIL","result":"PASS"', 1),
                        raw + b"\n", b"x" * 65537, raw.replace(b"W1_RECEIPT ", b"", 1)):
            with self.assertRaises(ValueError):
                validate(altered)


if __name__ == "__main__":
    unittest.main()
