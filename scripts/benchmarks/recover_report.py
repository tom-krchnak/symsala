#!/usr/bin/env python3
"""Rebuild results.csv from saved task results without restarting workers."""

import argparse
import json
from pathlib import Path
import time

from run import report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--watch-pid", type=int,
        help="refresh until the campaign process exits")
    args = parser.parse_args()

    tasks = json.loads((args.output / "tasks.json").read_text())
    process = Path(f"/proc/{args.watch_pid}/stat") \
        if args.watch_pid is not None else None

    while True:
        running = False
        if process is not None:
            try:
                running = process.read_text().rsplit(")", 1)[1].split()[0] != "Z"
            except FileNotFoundError:
                pass

        rows = []
        completed = 0
        for task in tasks:
            try:
                result = json.loads((args.output / task["directory"]
                    / "result.json").read_text())
            except FileNotFoundError:
                rows.append(task)
            else:
                rows.append({**task, **result})
                completed += 1

        report(args.output, rows)
        print(f"{completed}/{len(tasks)} results published", flush=True)
        if completed == len(tasks) or not running:
            break

        time.sleep(10)


if __name__ == "__main__":
    main()
