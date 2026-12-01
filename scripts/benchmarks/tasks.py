"""Select Test-Comp task manifests, not arbitrary C files in their directories."""

from pathlib import Path
import glob

import yaml


SETS = (
    "Arrays",
    "BitVectors",
    "ControlFlow",
    "ECA",
    "Floats",
    "Heap",
    "Loops",
    "ProductLines",
    "Recursive",
    "Sequentialized",
    "XCSP",
    "Hardware",
    "SoftwareSystems-BusyBox",
    "SoftwareSystems-coreutils",
    "SoftwareSystems-OpenBSD",
    "SoftwareSystems-DeviceDriversLinux64",
    "SoftwareSystems-Intel-TDX-Module",
)


def select_tasks(root, sets=SETS):
    root = Path(root).resolve()
    membership = {}
    for name in sets:
        set_file = root / f"{name}.set"
        for line in set_file.read_text().splitlines():
            pattern = line.split("#", 1)[0].strip()
            if not pattern:
                continue

            matches = sorted(glob.glob(str(root / pattern)))
            if not matches:
                raise ValueError(f"{set_file}: pattern matches no tasks: {pattern}")

            for match in matches:
                path = Path(match).resolve()
                path.relative_to(root)
                membership.setdefault(path, []).append(name)

    tasks = []
    for manifest, names in sorted(membership.items()):
        document = yaml.safe_load(manifest.read_text())
        properties = document.get("properties", [])
        goals = [entry["property_file"] for entry in properties
                 if Path(entry.get("property_file", "")).name \
                    == "coverage-error-call.prp"]
        if not goals:
            continue

        task = {
            "task": str(manifest.relative_to(root)),
            "manifest": str(manifest),
            "sets": sorted(set(names)),
            "source": "",
            "property": "",
            "data_model": ""
        }

        try:
            if len(goals) != 1:
                raise ValueError("expected one coverage-error-call property")

            source = document.get("input_files")
            if not isinstance(source, str) or not source:
                raise ValueError("only single-source manifests are supported")

            source = (manifest.parent / source).resolve()
            source.relative_to(root)
            if not source.is_file():
                raise ValueError(f"missing source: {source}")

            goal = (manifest.parent / goals[0]).resolve()
            goal.relative_to(root)
            if not goal.is_file():
                raise ValueError(f"missing property: {goal}")

            options = document.get("options", {})
            model = options.get("data_model")
            if model not in ("ILP32", "LP64") or options.get("language") != "C":
                raise ValueError(f"unsupported task options: {options}")

            task.update(source=str(source), property=str(goal), data_model=model)

        except ValueError as error:
            # Do not silently drop selected tasks we cannot execute.
            task["input_error"] = str(error)

        tasks.append(task)

    return tasks
