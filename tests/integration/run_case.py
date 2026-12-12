#!/usr/bin/env python3
"""C -> SALA -> generated witness -> TestCoCa helper, invoked by lit RUN lines."""

import argparse
import hashlib
import math
import os
from pathlib import Path
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time
import xml.etree.ElementTree as ET


RESULTS = {
    "covered": "COVERED(error-call)",
    "not-covered": "NOT_COVERED(error-call)",
    "incomplete": "UNKNOWN(error-call)",
}


def execute(command, work, name, timeout, deadline, expected_status=0):
    timeout = min(timeout, deadline - time.monotonic())
    if timeout <= 0:
        raise RuntimeError(f"{name}: total case deadline exhausted")

    (work / f"{name}.command").write_text(shlex.join(map(str, command)) + "\n")
    status_file = work / f"{name}.status"

    with (
        (work / f"{name}.stdout").open("w") as out,
        (work / f"{name}.stderr").open("w") as err,
    ):
        try:
            process = subprocess.Popen(
                list(map(str, command)), stdout=out, stderr=err,
                start_new_session=True, cwd=work,
            )
        except OSError as error:
            status_file.write_text(f"launch failed: {error}\n")
            raise RuntimeError(f"{name}: cannot start {command[0]}: {error}") from error

        try:
            status = process.wait(timeout=timeout)
        except BaseException:
            try:
                os.killpg(process.pid, signal.SIGTERM)
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass

            process.wait()
            status_file.write_text(f"interrupted (status {process.returncode})\n")
            raise

    status_file.write_text(str(status) + "\n")
    stdout = (work / f"{name}.stdout").read_text()
    stderr = (work / f"{name}.stderr").read_text()

    if status != expected_status:
        raise RuntimeError(f"{name}: exit {status}\n{stderr[-4000:]}\n{stdout[-4000:]}")

    return stdout, stderr


def prepare_workspace(work):
    marker = work / ".symsala-integration-test-work"

    if work.is_symlink():
        raise ValueError("refusing a symlink workspace")

    if work.exists():
        if not marker.is_file():
            raise ValueError("refusing to clean a non-test workspace")

        shutil.rmtree(work)

    work.mkdir(parents=True)
    marker.touch()


def check_result(stdout, stderr, expected, diagnostic=None):
    if stdout.splitlines() != [RESULTS[expected]]:
        raise ValueError(f"executor: expected {expected},"
            + f" got stdout {stdout!r}; stderr {stderr[-2000:]!r}")

    if expected == "incomplete" and not diagnostic:
        raise ValueError("incomplete expectations require --stderr-contains")

    if diagnostic and diagnostic not in stderr:
        raise ValueError(f"executor: missing diagnostic {diagnostic!r}, got {stderr!r}")

    if expected == "not-covered" and stderr.strip():
        raise ValueError(f"executor: unexpected diagnostic: {stderr}")


def run_case(args):
    source, clang, tools, executor, testcoca = map(Path.resolve, (
        args.source, args.clang, args.salac_bin, args.executor, args.testcoca,
    ))

    work = args.work_dir.absolute()
    if work.is_symlink():
        raise ValueError("refusing a symlink workspace")

    work = work.resolve()
    prop = args.property
    if prop is None and args.target is None:
        prop = Path(__file__).parent / "coverage-error-call.prp"
    if prop is not None:
        prop = prop.resolve()

    inputs = [source, clang, tools, executor, testcoca]
    if prop is not None:
        inputs.append(prop)

    if any(path == work or work in path.parents for path in inputs):
        raise ValueError("inputs and tools must be outside the test workspace")

    if args.target is not None and not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", args.target):
        raise ValueError("invalid error-call target")

    if args.expect == "incomplete" and not args.stderr_contains:
        raise ValueError("incomplete expectations require --stderr-contains")
    if args.expect_generation_failure and args.expect != "covered":
        raise ValueError("generation failure requires independently confirmed coverage")

    for timeout in (args.timeout, args.testcoca_timeout, args.total_timeout):
        if not math.isfinite(timeout) or timeout <= 0:
            raise ValueError("timeouts must be finite and positive")

    prepare_workspace(work)
    deadline = time.monotonic() + args.total_timeout
    if args.target is not None:
        prop = work / "goal.prp"
        prop.write_text(f"COVER( init(main()), FQL(COVER EDGES(@CALL({args.target}))) )\n")

    os.environ["PATH"] = str(clang.parent) + os.pathsep + os.environ.get("PATH", "")
    local_source = work / source.name
    shutil.copyfile(source, local_source)
    llvm = work / "input.ll"
    simplified = work / "input.sim.ll"
    raw = work / "input.raw.json"
    optimized = work / "input.json"
    run = work / "symsala-output"

    # Keep property-relevant call boundaries; no general instrumentation claim.
    execute([clang, "-O0", "-fno-inline", "-gline-tables-only", "-Xclang",
        "-disable-lifetime-markers", "-S", "-emit-llvm", "-m64",
        local_source, "-o", llvm], work, "clang", args.timeout, deadline)
    execute([tools / "llvm2llvm", "--input", llvm, "--output", simplified],
        work, "llvm2llvm", args.timeout, deadline)
    execute([tools / "llvm2sala", "--input", simplified, "--output", raw,
        "--entry", "main"], work, "llvm2sala", args.timeout, deadline)
    execute([tools / "sala2sala", "--input", raw, "--output", optimized],
        work, "sala2sala", args.timeout, deadline)

    optimizations = []
    if args.finite_input:
        optimizations.append("--finite-input")
    if args.fold_branches:
        optimizations.append("--fold-branches")
    if args.testcomp:
        optimizations.append("--testcomp")

    stdout, stderr = execute([
        executor,
        *optimizations,
        "--search", args.search,
        "--property", prop,
        "--generate-tests",
        "--source", local_source,
        "--data-model", "LP64",
        "--output-dir", run,
        optimized,
    ], work, "executor", args.timeout, deadline,
        expected_status=1 if args.expect_generation_failure else 0)

    check_result(stdout, stderr, args.expect,
        args.stderr_contains or args.expect_generation_failure)

    suite = run / "tests"
    metadata = ET.parse(suite / "metadata.xml").getroot()
    copied_source = run / "source" / source.name
    copied_bytes = copied_source.read_bytes()

    if copied_bytes != local_source.read_bytes():
        raise ValueError("source was not copied faithfully")

    if metadata.findtext("programhash") != hashlib.sha1(copied_bytes).hexdigest():
        raise ValueError("metadata does not contain the source-copy hash")

    if metadata.findtext("architecture") != "64bit":
        raise ValueError("metadata has the wrong architecture")

    tests = sorted(suite.glob("test*.xml"))
    expected_tests = (
        1 if args.expect == "covered"
            and not args.expect_generation_failure else 0
    )
    if len(tests) != expected_tests:
        raise ValueError(f"unexpected generated testcases: {tests}")

    print(stdout, end="" if stdout.endswith("\n") else "\n")

    # Native validation must use the source owned by the generated output.
    local_source.unlink()
    if args.expect_generation_failure:
        print("Test generation: refused non-replayable input as expected")
        return
    if args.expect != "covered":
        return

    verdict, _ = execute([sys.executable, testcoca, "--input_file",
        copied_source, "--test_suite", suite, "--goal", prop, "--output_dir",
        work / "testcoca"], work, "testcoca", args.testcoca_timeout, deadline)

    if "Result: TRUE" not in verdict.splitlines():
        raise ValueError(f"TestCoCa did not confirm coverage:\n{verdict}")

    print("TestCoCa: covered")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("source", "clang", "salac-bin", "executor", "testcoca", "work-dir"):
        parser.add_argument("--" + key, type=Path, required=True)

    prop = parser.add_mutually_exclusive_group()
    prop.add_argument("--property", type=Path)
    prop.add_argument("--target")
    parser.add_argument("--expect", choices=RESULTS, required=True)
    parser.add_argument("--expect-generation-failure")
    parser.add_argument("--search", choices=("dfs", "bfs", "astar", "astar2",
        "scout:dfs,astar", "scout:greedy,astar"), default="dfs")
    parser.add_argument("--finite-input", action="store_true")
    parser.add_argument("--fold-branches", action="store_true")
    parser.add_argument("--testcomp", action="store_true")
    parser.add_argument("--stderr-contains")
    parser.add_argument("--timeout", type=float, default=20)
    parser.add_argument("--testcoca-timeout", type=float, default=120)
    parser.add_argument("--total-timeout", type=float, default=210)
    args = parser.parse_args()

    def interrupted(_signal, _frame):
        raise RuntimeError("case interrupted")

    previous = signal.signal(signal.SIGTERM, interrupted)
    try:
        run_case(args)
    except (OSError, RuntimeError, ValueError, ET.ParseError, subprocess.TimeoutExpired) as error:
        print(f"FAIL: {args.source}: {error}\nArtifacts: {args.work_dir}", file=sys.stderr)
        return 1
    finally:
        signal.signal(signal.SIGTERM, previous)
    return 0


if __name__ == "__main__":
    sys.exit(main())
