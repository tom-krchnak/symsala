#!/usr/bin/env python3
"""One pipeline, run inside runexec's process-tree resource limits."""

import json
import os
from pathlib import Path
import re
import resource
import shlex
import signal
import subprocess
import sys
import time
import xml.etree.ElementTree as ET


def save(path, value):
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(value, indent=2) + "\n")
    temporary.replace(path)


def tail(path, size=16000):
    if not path.exists():
        return ""

    with path.open("rb") as stream:
        stream.seek(max(0, path.stat().st_size - size))
        return stream.read().decode(errors="replace")


def diagnose(text, returncode):
    oom_substrings = (
        "bad_alloc",
        "out of memory",
        "cannot allocate memory",
        "memory allocation failed",
        "LLVM ERROR: out of memory"
    )

    if re.search("|".join(oom_substrings), text, re.IGNORECASE):
        return "memory_limit", \
            "allocation failure reported by tool (not necessarily a cgroup OOM)"

    if returncode < 0:
        return "crash", f"signal {signal.Signals(-returncode).name}"

    external = re.search(r"unsupported: function call:\s*([^\s]+)", text)
    if external:
        return "unsupported_external", external.group(1)

    unsupported = re.search(r"unsupported:\s*([^\n]+)", text, re.I)
    if unsupported:
        return "unsupported", unsupported.group(1)

    assert_substrings = (
        "Assertion .* failed",
        "Assertion failed",
        "Segmentation fault",
        "LLVM ERROR:",
        "PLEASE submit a bug report"
    )

    if re.search("|".join(assert_substrings), text):
        return "crash", text.strip()[-1500:]

    return "error", text.strip()[-1500:] or f"exit {returncode}"


class Pipeline:
    def __init__(self, work):
        self.work = work
        config_path = work.parent.parent / "configuration.json"
        self.config = json.loads(config_path.read_text())
        self.task = json.loads((work / "task.json").read_text())
        self.phases = []
        self.env = os.environ.copy()
        self.env["PATH"] = str(Path(self.config["clang"]).parent) \
            + os.pathsep + self.env.get("PATH", "")
        self.env["CPATH"] = str(Path(self.task["source"]).parent) \
            + os.pathsep + self.env.get("CPATH", "")

    def command(self, phase, command):
        command = list(map(str, command))
        save(self.work / "state.json", {"phase": phase, "command": command})

        (self.work / f"{phase}.command").write_text(shlex.join(command) + "\n")
        started = time.monotonic()

        with (self.work / f"{phase}.stdout").open("w") as out, \
                (self.work / f"{phase}.stderr").open("w") as err:
            result = subprocess.run(
                command, cwd=self.work, env=self.env,
                stdout=out, stderr=err, check=False
            )

        self.phases.append({
            "phase": phase,
            "seconds": time.monotonic() - started,
            "returncode": result.returncode}
        )

        save(self.work / f"{phase}.result.json", self.phases[-1])
        return result.returncode

    def failed(self, phase, code):
        diagnostic = tail(self.work / f"{phase}.stderr") \
            + tail(self.work / f"{phase}.stdout")
        status, detail = diagnose(diagnostic, code)

        return {"status": status, "phase": phase, "detail": detail}

    def analyze(self):
        tools = Path(self.config["salac_bin"])
        source = Path(self.task["source"])
        model = self.task[ "data_model" ]
        search = [ "--search", self.config.get("search", "astar") ]

        clang_commands = [
            self.config[ "clang" ],
            "-O0", "-fno-inline", "-gline-tables-only",
            "-Xclang", "-disable-lifetime-markers",
            "-Wno-everything", "-fbracket-depth=1024",
            "-S", "-emit-llvm",
            "-m32" if model == "ILP32" else "-m64",
            source, "-o", "input.ll"
        ]
        llvm2llvm_commands = [
            tools / "llvm2llvm",
            "--input", "input.ll",
            "--output", "input.sim.ll"
        ]
        llvm2sala_commands = [
            tools / "llvm2sala",
            "--input", "input.sim.ll",
            "--output", "input.raw.json",
            "--entry", "main"
        ]
        optimizer_commands = [
            tools / "sala2sala",
            "--input", "input.raw.json",
            "--output", "input.json"
        ]
        executor_commands = [
            self.config["executor"],
            *search,
            "--property", self.task["property"],
            "--generate-tests",
            "--source", source,
            "--data-model", model,
            "--output-dir", self.work / "symsala-output",
            "input.json"
        ]
        commands = [
            ("compiler", clang_commands),
            ("llvm2llvm", llvm2llvm_commands),
            ("llvm2sala", llvm2sala_commands),
            ("optimizer", optimizer_commands),
            ("executor", executor_commands),
        ]

        for phase, command in commands:
            code = self.command(phase, command)
            if code:
                result = self.failed(phase, code)
                output = tail(self.work / "executor.stdout").splitlines()
                if phase == "executor" and "COVERED(error-call)" in output:
                    result["status"] = "test_generation_failed"

                return result

        stdout = tail(self.work / "executor.stdout").splitlines()
        if stdout == ["NOT_COVERED(error-call)"]:
            if tail(self.work / "executor.stderr").strip():
                result = self.failed("executor", 0)
                if result["status"] == "error":
                    result["status"] = "execution_error"
                return result

            return {
                "status": "not_covered",
                "phase": "executor",
                "detail": "executor exhausted without reaching the target"
                    " or reporting execution errors"
            }

        if stdout != ["COVERED(error-call)"]:
            result = self.failed("executor", 0)
            if result["status"] == "error":
                result["status"] = "incomplete"
            return result

        suite = self.work / "symsala-output" / "tests"
        if not list(suite.glob("test*.xml")):
            return {
                "status": "missing_test",
                "phase": "executor",
                "detail": "coverage reported without a generated test"
            }

        return {
            "status": "generated",
            "phase": "executor",
            "detail": "awaiting TestCoCa"
        }

    def replay(self):
        run = self.work / "symsala-output"
        suite = run / "tests"
        metadata = ET.parse(suite / "metadata.xml").getroot()
        is_ilp32 = self.task["data_model"] == "ILP32"
        architecture = "32bit" if is_ilp32 else "64bit"

        if metadata.findtext("architecture") != architecture:
            return {
                "status": "replay_failed",
                "phase": "testcoca",
                "detail": "test metadata architecture mismatch"
            }
        source = run / "source" / Path(self.task["source"]).name
        command = [
            sys.executable,
            self.config["testcoca"],
            "--input_file", source,
            "--test_suite", suite,
            "--goal", self.task["property"],
            "--output_dir", self.work / "testcoca"
        ]
        if self.task["data_model"] == "ILP32":
            command.append("--m32")

        code = self.command("testcoca", command)
        if code:
            return self.failed("testcoca", code)

        stdout = tail(self.work / "testcoca.stdout")
        report_path = self.work / "testcoca" / "result.json"
        try:
            report = json.loads(report_path.read_text())
            save(self.work / "testcoca-result.json", report)
            coverage = report["coverage"]

            passed = not isinstance(coverage, bool) and float(coverage) == 1.0
            passed = passed and re.findall(r"^Result: (TRUE|FALSE)$",
                stdout, re.MULTILINE) == ["TRUE"]

        except (OSError, ValueError, KeyError, TypeError) as error:
            return {
                "status": "replay_failed",
                "phase": "testcoca",
                "detail": f"invalid TestCoCa report: {error}"}

        return {
            "status": "passed" if passed else "replay_failed",
            "phase": "testcoca",
            "detail": "native coverage confirmed" if passed \
                else "native coverage not confirmed"}


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    mode, directory = sys.argv[1:]
    work = Path(directory).resolve()

    try:
        pipeline = Pipeline(work)
        result = pipeline.analyze() if mode == "analysis" \
            else pipeline.replay()

    except Exception as error:
        result = {
            "status": "harness_error",
            "phase": mode,
            "detail": f"{type(error).__name__}: {error}"
        }

    save(work / f"{mode}-result.json", result)


if __name__ == "__main__":
    main()
