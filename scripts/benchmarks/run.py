#!/usr/bin/env python3
"""Run selected Test-Comp error-call tasks; see README.md beside this script."""

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from contextlib import contextmanager
import csv
import fcntl
import json
import hashlib
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import threading

from tasks import SETS, select_tasks
from worker import save, tail


ROOT = Path(__file__).resolve().parents[2]
WORKER = Path(__file__).with_name("worker.py")
FIELDS = (
    "task",
    "sets",
    "status",
    "phase",
    "seconds",
    "analysis_seconds",
    "replay_seconds",
    "analysis_cpu_seconds",
    "replay_cpu_seconds",
    "analysis_peak_bytes",
    "replay_peak_bytes",
    "detail",
    "directory"
)


def report(output, rows):
    temporary = output / f"results.csv.{os.getpid()}.tmp"
    with temporary.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=FIELDS)
        writer.writeheader()

        for row in rows:
            fields = {key: row.get(key, "") for key in FIELDS}
            if isinstance(fields["sets"], list):
                fields["sets"] = ";".join(fields["sets"])

            writer.writerow(fields)

    temporary.replace(output / "results.csv")


def parse_metrics(text):
    return dict(line.split("=", 1) \
        for line in text.splitlines() if "=" in line)


def limited_result(work, mode, metrics, wrapper_code):
    phase = mode
    if (work / "state.json").exists():
        phase = json.loads((work / "state.json").read_text())["phase"]

    reason = metrics.get("terminationreason", "")
    if reason:
        status = "memory_limit" if reason == "memory" \
            else "timeout" if "time" in reason \
            else "interrupted"

        return {
            "status": status,
            "phase": phase,
            "detail": f"runexec: {reason}"
        }

    missing_exit = "returnvalue" not in metrics and "exitsignal" not in metrics
    if wrapper_code or missing_exit:
        return {
            "status": "harness_error",
            "phase": phase,
            "detail": tail(work / f"{mode}-runexec.stderr")[-1500:] \
                or "runexec failed without resource measurements"
        }
    if "exitsignal" in metrics:
        return {
            "status": "crash",
            "phase": phase,
            "detail": f"worker signal {metrics['exitsignal']}"
        }

    result_path = work / f"{mode}-result.json"
    if metrics.get("returnvalue") != "0" or not result_path.exists():
        return {
            "status": "harness_error",
            "phase": phase,
            "detail": tail(work / f"{mode}-worker.log")[-1500:] \
                or "worker produced no result"
        }

    return json.loads(result_path.read_text())


class Runner:
    def __init__(self, config, output):
        self.config = config
        self.output = output
        self.stopped = threading.Event()
        self.lock = threading.Lock()
        self.processes = set()

    def interrupt(self, *_):
        self.stopped.set()
        with self.lock:
            for process in self.processes:
                if process.poll() is None:
                    try:
                        # runexec kills the entire cgroup
                        process.send_signal(signal.SIGINT)
                    except ProcessLookupError:
                        pass

    def bounded(self, mode, work):
        seconds = self.config["time_limit"] if mode == "analysis" \
            else self.config["replay_time_limit"]
        memory = self.config["memory_limit_mb"] if mode == "analysis" \
            else self.config["replay_memory_limit_mb"]
        command = [
            self.config["runexec"],
            "--no-container",
            "--quiet",
            "--require-cgroup-subsystem", "memory",
            "--set-cgroup-value", "memory.swap.max=0",
                "--memlimit", str(memory * 1_000_000),
            "--timelimit", str(seconds),
            "--walltimelimit", str(seconds),
            "--output", str(work / f"{mode}-worker.log"),
            "--maxOutputSize", "1000000", "--",
            sys.executable, str(WORKER), mode, str(work)
        ]
        save(work / f"{mode}-runexec.command.json", command)

        with (work / f"{mode}-runexec.stderr").open("w") as err:
            process = subprocess.Popen(command, stdout=subprocess.PIPE,
                stderr=err, text=True)

            with self.lock:
                self.processes.add(process)
                if self.stopped.is_set() and process.poll() is None:
                    process.send_signal(signal.SIGINT)
            try:
                stdout, _ = process.communicate()
            finally:
                with self.lock:
                    self.processes.discard(process)

        (work / f"{mode}-usage.txt").write_text(stdout)
        metrics = parse_metrics(stdout)
        result = limited_result(work, mode, metrics, process.returncode)
        if self.stopped.is_set():
            result = {
                "status": "interrupted",
                "phase": result["phase"],
                "detail": "campaign interrupted"
            }

        return result, metrics

    def one(self, task):
        if self.stopped.is_set():
            return dict(task, status="pending",
                detail="not started: campaign interrupted")

        work = self.output / task["directory"]
        work.mkdir(parents=True)
        save(work / "task.json", task)

        print(f"START {task['task']}", flush=True)
        result = dict(task)

        try:
            if "input_error" in task:
                result.update(
                    status="unsupported_input",
                    phase="input",
                    detail=task["input_error"]
                )
                return result

            outcome, analysis = self.bounded("analysis", work)
            result.update(outcome)
            result.update(
                analysis_seconds=analysis.get("walltime", "0s").removesuffix("s"),
                analysis_cpu_seconds=analysis.get("cputime", "0s").removesuffix("s"),
                analysis_peak_bytes=analysis.get("memory", "").removesuffix("B")
            )

            if result["status"] == "generated" and not self.stopped.is_set():
                with replay_lock(self.stopped) as acquired:
                    if acquired:
                        print(f"REPLAY {task['task']}", flush=True)

                        outcome, replay = self.bounded("replay", work)
                        result.update(outcome)
                        result.update(
                            replay_seconds=replay.get("walltime", "0s").removesuffix("s"),
                            replay_cpu_seconds=replay.get("cputime", "0s").removesuffix("s"),
                            replay_peak_bytes=replay.get("memory", "").removesuffix("B")
                        )

            if self.stopped.is_set() and result["status"] == "generated":
                result.update(
                    status="interrupted",
                    phase="testcoca",
                    detail="interrupted before replay"
                )

        except Exception as error:
            result.update(
                status="harness_error",
                detail=f"{type(error).__name__}: {error}"
            )

        finally:
            seconds = float(result.get("analysis_seconds", 0)) \
                + float(result.get("replay_seconds", 0))
            result["seconds"] = round(seconds, 6)

            save(work / "result.json", result)
            if not self.config["keep_intermediates"]:
                cleanup(work)

        return result


@contextmanager
def replay_lock(stopped):
    directory = Path("/tmp") / f"symsala-testcoca-{os.getuid()}"
    directory.mkdir(mode=0o700, exist_ok=True)
    unsafe_directory = (directory.is_symlink() or directory.stat().st_uid != os.getuid()
                        or directory.stat().st_mode & 0o077)
    if unsafe_directory:
        raise RuntimeError(f"unsafe TestCoCa lock directory: {directory}")

    flags = os.O_CREAT | os.O_RDWR | os.O_CLOEXEC | os.O_NOFOLLOW
    fd = os.open(directory / "replay.lock", flags, 0o600)

    try:
        acquired = False
        while not stopped.is_set():
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
                acquired = True
                break

            except BlockingIOError:
                stopped.wait(0.1)

        yield acquired
    finally:
        os.close(fd)


def cleanup(work):
    for name in ("input.ll", "input.sim.ll", "input.raw.json", "input.json"):
        (work / name).unlink(missing_ok=True)
    for html in work.glob("*.html"):
        html.unlink()

    shutil.rmtree(work / "testcoca", ignore_errors=True)


def preflight(config, output):
    command = [
        config["runexec"],
        "--no-container",
        "--quiet",
        "--require-cgroup-subsystem", "memory",
        "--set-cgroup-value","memory.swap.max=0", "--memlimit", "100000000",
        "--timelimit", "5", "--walltimelimit", "5",
        "--output", str(output / "preflight.log"),
        "--", "/bin/true"
    ]
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    save(output / "preflight.json", {
        "command": command,
        "stdout": result.stdout,
        "stderr": result.stderr
    })

    if result.returncode or parse_metrics(result.stdout).get("returnvalue") != "0":
        raise RuntimeError(f"runexec/cgroup preflight failed: {result.stderr}")


def parse_arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path,
        default=ROOT / "data/sv-benchmarks/c")
    parser.add_argument("--output", type=Path, required=True,
        help="new directory, never overwritten")
    parser.add_argument("--build", type=Path,
        default=ROOT / "build")
    parser.add_argument("--clang", type=Path,
        help="defaults to SYMSALA_TEST_CLANG in the build cache")
    parser.add_argument("--jobs", type=int,
        default=48)
    parser.add_argument("--search", choices=("dfs", "bfs", "astar", "progress-astar", "astar2"),
        default="astar")
    parser.add_argument("--time-limit", type=int,
        default=900)
    parser.add_argument("--memory-limit-mb", type=int,
        default=15000)
    parser.add_argument("--replay-time-limit", type=int,
        default=600)
    parser.add_argument("--replay-memory-limit-mb", type=int,
        default=7000)
    parser.add_argument("--set", choices=SETS, action="append", dest="sets",
        help="restrict the default selection")
    parser.add_argument("--task", action="append",
        help="restrict selection to exact relative .yml paths")
    parser.add_argument("--list-only", action="store_true",
        help="write task list/results template without running tools")
    parser.add_argument("--keep-intermediates", action="store_true")
    args = parser.parse_args()

    values = (
        args.jobs, args.time_limit,
        args.memory_limit_mb,
        args.replay_time_limit,
        args.replay_memory_limit_mb
    )

    for value in values:
        if value <= 0:
            parser.error("jobs and limits must be positive")

    return parser, args


def select_benchmarks(args, parser):
    tasks = select_tasks(args.data, args.sets or SETS)
    if args.task:
        requested = set(args.task)
        tasks = [task for task in tasks if task["task"] in requested]
        missing = requested - {task["task"] for task in tasks}
        if missing:
            parser.error(f"tasks not in the selected error-call sets: {sorted(missing)}")

    if not tasks:
        parser.error("no matching tasks")

    return tasks


def prepare_output(args, tasks):
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    for index, task in enumerate(tasks):
        task.update(directory=f"cases/{index:05d}", status="pending")

    config = {
        "data": str(args.data.resolve()),
        "sets": args.sets or SETS,
        "search": args.search,
        "jobs": args.jobs,
        "time_limit": args.time_limit,
        "memory_limit_mb": args.memory_limit_mb,
        "replay_time_limit": args.replay_time_limit,
        "replay_memory_limit_mb": args.replay_memory_limit_mb,
        "keep_intermediates": args.keep_intermediates
    }
    revision_file = args.data.resolve().parent / "revision.txt"
    if revision_file.is_file():
        config["data_revision"] = revision_file.read_text().strip()

    save(output / "tasks.json", tasks)
    save(output / "configuration.json", config)
    report(output, tasks)

    print(f"Selected {len(tasks)} tasks; report: {output / 'results.csv'}", flush=True)
    return config, output


def configure_tools(args, tasks, config, parser):
    build = args.build.resolve()
    clang = args.clang
    if clang is None:
        for line in (build / "CMakeCache.txt").read_text().splitlines():
            if line.startswith("SYMSALA_TEST_CLANG:FILEPATH="):
                clang = Path(line.split("=", 1)[1])
                break

    if clang is None:
        parser.error("cannot find Clang; pass --clang /path/to/clang")

    config.update(
        clang=str(clang.resolve()),
        salac_bin=str(build / "tools/salac/bin"),
        executor=str(build / "tools/symsala/symsala"),
        testcoca=str(build / "tools/testcoca/dist/TestCoCa.py"),
        runexec=shutil.which("runexec")
    )
    if not config["runexec"]:
        parser.error("runexec is required (install BenchExec)")

    tool_paths = [
        config["clang"],
        config["executor"],
        config["testcoca"],
        *(str(Path(config["salac_bin"]) / tool)
            for tool in ("llvm2llvm", "llvm2sala", "sala2sala"))
    ]
    for path in tool_paths:
        if not Path(path).is_file():
            parser.error(f"missing tool: {path};"
                + "build symsala, salac, and testcoca first")

    models = {task["data_model"] for task in tasks}
    distribution = Path(config["testcoca"]).parent
    for model in models - {""}:
        library_dir = distribution / ("lib32" if model == "ILP32" else "lib")
        for library in ("target", "iomodels", "connection", "utility"):
            if not (library_dir / f"lib{library}_Linux_Release.a").is_file():
                parser.error(f"missing {model} TestCoCa library in {library_dir};"
                    + "build testcoca32 for ILP32 replay")

    return build, tool_paths


def record_provenance(config, build, tool_paths):
    config["tool_sha256"] = {}
    for path in tool_paths:
        with Path(path).open("rb") as stream:
            sha256_tool = hashlib.file_digest(stream, "sha256").hexdigest();
            config["tool_sha256"][path] = sha256_tool

    config["git_commit"] = subprocess.check_output(
        ["git", "-C", ROOT, "rev-parse", "HEAD"], text=True).strip()
    config["git_status"] = subprocess.check_output(
        ["git", "-C", ROOT, "status", "--short"], text=True)
    cache = (build / "CMakeCache.txt").read_text()

    build_types = (line.split("=", 1)[1]
        for line in cache.splitlines()
            if line.startswith("CMAKE_BUILD_TYPE:STRING=")
    )
    config["build_type"] = next(build_types, "unknown")
    if config["build_type"] != "Release":
        print(f"Warning: benchmarking a {config['build_type']} build,"
           + " not Release", file=sys.stderr)



def run_campaign(config, output, tasks):
    runner = Runner(config, output)
    signal.signal(signal.SIGINT, runner.interrupt)
    signal.signal(signal.SIGTERM, runner.interrupt)
    rows = list(tasks)

    with ThreadPoolExecutor(max_workers=config["jobs"]) as pool:
        futures = {pool.submit(runner.one, task): index
            for index, task in enumerate(tasks)}

        for completed, future in enumerate(as_completed(futures), 1):
            index = futures[future]
            rows[index] = future.result()
            report(output, rows)

            row = rows[index]
            detail = " ".join(row.get("detail", "").split())[:300]
            print(f"[{completed}/{len(tasks)}] {row['task']}: {row['status']} "
                  f"({row.get('phase', '')}, {row.get('seconds', 0)}s) {detail}",
                  flush=True)

    return 130 if runner.stopped.is_set() else 0


def main():
    parser, args = parse_arguments()
    tasks = select_benchmarks(args, parser)
    config, output = prepare_output(args, tasks)
    if args.list_only:
        return 0

    build, tool_paths = configure_tools(args, tasks, config, parser)
    record_provenance(config, build, tool_paths)
    save(output / "configuration.json", config)
    preflight(config, output)
    return run_campaign(config, output, tasks)


if __name__ == "__main__":
    sys.exit(main())
