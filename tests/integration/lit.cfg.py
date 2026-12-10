import os
import shlex
import sys

import lit.formats
import lit.Test


if not hasattr(config, "symsala_tools"):
    lit_config.fatal("Run lit against the configured build/tests/integration directory")

# Some packaged lit versions classify XPASS as non-fatal. Require removal of
# stale XFAIL markers rather than silently accepting unexpectedly fixed tests.
lit.Test.XPASS.isFailure = True

config.name = "symsala-integration"
config.test_format = lit.formats.ShTest(execute_external=False)
# TestCoCa uses a fixed shared-memory name; don't overlap native validations.
lit_config.parallelism_groups["testcoca"] = 1
config.parallelism_group = "testcoca"
config.suffixes = [".c", ".test"]
config.test_source_root = config.symsala_source_root
config.test_exec_root = config.symsala_exec_root
config.excludes = ["README.md", "CMakeLists.txt", "lit.cfg.py", "lit.site.cfg.py.in", "run_case.py"]
config.available_features.update(["posix", "lp64", "clang-o0", "sala-opt"])
if sys.platform == "linux":
    config.available_features.add("linux")
if lit_config.maxIndividualTestTime == 0:
    lit_config.maxIndividualTestTime = 250

if os.name != "posix":
    lit_config.fatal("The integration pipeline currently requires POSIX process handling")

tools = config.symsala_tools
command = [tools["python"], os.path.join(config.test_source_root, "run_case.py")]
for option, key in [("clang", "clang"), ("salac-bin", "salac_bin"),
                    ("executor", "executor"), ("testcoca", "testcoca")]:
    command.extend(["--" + option, tools[key]])
config.substitutions.append(("%symsala_case", shlex.join(command)))
config.substitutions.append(("%symsala", shlex.quote(tools["executor"])))
