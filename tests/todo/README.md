# Deferred integration cases

Files here are outside the active `tests/integration/` suite. Keep their `RUN:`
lines and expected results: re-enable them by moving the C files back to the
corresponding integration category after optimization work.

## Symbolic scalar memory performance

Deferred at the user's request:

- `memory/symbolic_store.c`
- `memory/symbolic_initialization.c`
- `memory/symbolic_heap_callee.c`

All three exceeded the 20-second executor deadline under both DFS and A*.
A debugger sample of `symbolic_store` stopped in `Z3_solver_check` during scalar
load-outcome feasibility, rather than in search scheduling. Investigate array
expression growth and solver-query costs before restoring these cases; do not
weaken their `covered` expectations or increase deadlines just to make them pass.

Symbolic scalar unit tests and the passing `memory/symbolic_load.c` integration
case remain active. The deferred cases are not counted as passing coverage.

Rechecked during the memory-fast-path work: all three still exceeded the unchanged
20-second executor deadline under both DFS and A*. Byte-selection memoization,
concrete scalar reads, and sparse page copying alone do not resolve these cases.
Their `covered` expectations and deadlines remain unchanged.

`tests/unit/mem/fast_paths_test.cpp` now also mirrors their memory operations at
both pointer widths: indexed word stores, initializedness after an indexed byte
store, and symbolic-size heap updates followed by free. These unit regressions
check exact symbolic results and satisfiable goal conditions; they do not replace
full executor/callee scheduling or native witness validation.
