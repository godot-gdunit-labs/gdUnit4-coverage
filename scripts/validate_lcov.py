#!/usr/bin/env python3
"""Validates an LCOV tracefile for spec conformance.

Checks per record (TN/SF/FN/FNDA/FNF/FNH/BRDA/BRF/BRH/DA/LF/LH/end_of_record):
syntax, and that the summary counters match the detail records
(FNF/FNH vs FN/FNDA, BRF/BRH vs BRDA, LF/LH vs DA).

Usage: python scripts/validate_lcov.py <tracefile>
Exit code 0 = valid, 1 = violations found (printed to stdout).
"""

import re
import sys


def fail(errors: list, line_no: int, message: str) -> None:
    errors.append(f"line {line_no}: {message}")


def validate(path: str) -> list:
    errors = []
    in_record = False
    functions = {}
    fnda = {}
    branches = []
    lines = {}
    summary = {}
    sf = ""

    with open(path, encoding="utf8") as tracefile:
        for line_no, raw in enumerate(tracefile, 1):
            line = raw.rstrip("\n")
            if not line:
                continue
            if line.startswith("TN:"):
                continue
            if line.startswith("SF:"):
                if in_record:
                    fail(errors, line_no, "SF inside an open record (missing end_of_record)")
                in_record = True
                sf = line[3:]
                functions, fnda, branches, lines, summary = {}, {}, [], {}, {}
            elif line == "end_of_record":
                if not in_record:
                    fail(errors, line_no, "end_of_record without SF")
                fnf, fnh = summary.get("FNF"), summary.get("FNH")
                if fnf is not None and fnf != len(functions):
                    fail(errors, line_no, f"{sf}: FNF={fnf} but {len(functions)} FN records")
                hit = sum(1 for calls in fnda.values() if calls > 0)
                if fnh is not None and fnh != hit:
                    fail(errors, line_no, f"{sf}: FNH={fnh} but {hit} functions with FNDA>0")
                for name in fnda:
                    if name not in functions:
                        fail(errors, line_no, f"{sf}: FNDA for undeclared function '{name}'")
                brf, brh = summary.get("BRF"), summary.get("BRH")
                if brf is not None and brf != len(branches):
                    fail(errors, line_no, f"{sf}: BRF={brf} but {len(branches)} BRDA records")
                taken_count = sum(1 for taken in branches if taken not in ("-", "0"))
                if brh is not None and brh != taken_count:
                    fail(errors, line_no, f"{sf}: BRH={brh} but {taken_count} BRDA arms taken")
                lf, lh = summary.get("LF"), summary.get("LH")
                if lf is not None and lf != len(lines):
                    fail(errors, line_no, f"{sf}: LF={lf} but {len(lines)} DA records")
                lines_hit = sum(1 for hits in lines.values() if hits > 0)
                if lh is not None and lh != lines_hit:
                    fail(errors, line_no, f"{sf}: LH={lh} but {lines_hit} DA records with hits")
                in_record = False
            elif not in_record:
                fail(errors, line_no, f"record outside SF section: {line[:40]}")
            elif line.startswith("FN:"):
                match = re.fullmatch(r"FN:(\d+),(\S+)", line)
                if not match:
                    fail(errors, line_no, f"malformed FN record: {line}")
                else:
                    functions[match.group(2)] = int(match.group(1))
            elif line.startswith("FNDA:"):
                match = re.fullmatch(r"FNDA:(\d+),(\S+)", line)
                if not match:
                    fail(errors, line_no, f"malformed FNDA record: {line}")
                else:
                    fnda[match.group(2)] = int(match.group(1))
            elif line.startswith("BRDA:"):
                match = re.fullmatch(r"BRDA:(\d+),(\d+),(\d+),(\d+|-)", line)
                if not match:
                    fail(errors, line_no, f"malformed BRDA record: {line}")
                else:
                    branches.append(match.group(4))
            elif line.startswith("DA:"):
                match = re.fullmatch(r"DA:(\d+),(\d+)", line)
                if not match:
                    fail(errors, line_no, f"malformed DA record: {line}")
                else:
                    lines[int(match.group(1))] = int(match.group(2))
            elif match := re.fullmatch(r"(FNF|FNH|BRF|BRH|LF|LH):(\d+)", line):
                summary[match.group(1)] = int(match.group(2))
            else:
                fail(errors, line_no, f"unknown record: {line[:40]}")
    if in_record:
        fail(errors, 0, "tracefile ends inside an open record")
    return errors


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 1
    errors = validate(sys.argv[1])
    if errors:
        print(f"INVALID: {len(errors)} violations")
        for error in errors[:50]:
            print(f"  {error}")
        return 1
    print("VALID: tracefile conforms (records + summary counters consistent)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
