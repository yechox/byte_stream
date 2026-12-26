#!/usr/bin/env python3

import argparse
import csv
import sys
from decimal import Decimal, InvalidOperation


def decimal_number(text):
    try:
        number = Decimal(text)
    except (InvalidOperation, TypeError):
        raise ValueError("invalid decimal number") from None
    if not number.is_finite() or abs(number.adjusted()) > 308:
        raise ValueError("number outside supported range")
    return number


def read_results(path):
    with open(path, newline="", encoding="utf-8") as source:
        rows = csv.DictReader(source, strict=True)
        required = {"benchmark", "median_ns"}
        if not rows.fieldnames or any(rows.fieldnames.count(key) != 1 for key in required):
            raise ValueError(f"{path}: expected CSV columns {sorted(required)}")

        results = {}
        for row in rows:
            line_number = rows.line_num
            if None in row:
                raise ValueError(f"{path}:{line_number}: extra CSV fields")
            name = (row["benchmark"] or "").strip()
            if not name:
                raise ValueError(f"{path}:{line_number}: empty benchmark name")
            if name in results:
                raise ValueError(f"{path}:{line_number}: duplicate benchmark {name!r}")
            try:
                value = decimal_number(row["median_ns"])
            except ValueError:
                raise ValueError(f"{path}:{line_number}: invalid median_ns for {name!r}") from None
            if value <= 0:
                raise ValueError(f"{path}:{line_number}: invalid median_ns for {name!r}")
            results[name] = value
        if not results:
            raise ValueError(f"{path}: no benchmark records")
        return results


def main():
    parser = argparse.ArgumentParser(description="Compare byte_stream benchmark CSV results")
    parser.add_argument("baseline")
    parser.add_argument("current")
    parser.add_argument("--max-regression-percent", type=decimal_number, default=Decimal("5"))
    args = parser.parse_args()

    if args.max_regression_percent < 0:
        parser.error("--max-regression-percent must be a finite non-negative number")

    try:
        baseline = read_results(args.baseline)
        current = read_results(args.current)
    except (OSError, ValueError, csv.Error) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2

    baseline_names = set(baseline)
    current_names = set(current)
    missing = sorted(baseline_names - current_names)
    added = sorted(current_names - baseline_names)
    if missing or added:
        if missing:
            print("missing benchmarks: " + ", ".join(missing), file=sys.stderr)
        if added:
            print("new benchmarks: " + ", ".join(added), file=sys.stderr)
        return 2

    print(f"benchmarks: {len(baseline)}")
    regressions = []
    for name in sorted(baseline):
        change = (current[name] - baseline[name]) * 100 / baseline[name]
        print(f"{name}: {change:+.2f}%")
        if current[name] * 100 > baseline[name] * (100 + args.max_regression_percent):
            regressions.append((name, change))

    if regressions:
        print(
            f"performance regression: {len(regressions)} benchmark(s) exceeded "
            f"{args.max_regression_percent:.2f}%",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
