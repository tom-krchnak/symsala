# Certified-feasible branch facts

A certified-feasible path may answer a whole binary branch using the existing
conservative, identity-based `PathCond::known_truth` lookup. Uncertified paths
and lookup misses retain normal solver queries and UNKNOWN/failure handling.

The shortcut runs before either arm query. It does not claim that a reusable
solver prefix was prepared: the next ordinary branch starts with prefix reuse
disabled. Successor selection, retained guards, feasibility certificates,
coverage checks and model extraction keep their normal behavior. Skipped
queries produce no query-observer events or solver-query counts.

The private two-case pilot reduced one completing case's queries by 73.90%
and its total compilation-through-native time by 14.37%, with the same witness.
It recovered no cases; the other case reached its memory limit in both variants.
These are bounded observations, not a general speedup or coverage guarantee.

The dedicated `exec-path-fact-branch` suite covers hits/misses, certificates,
conjunction limits, context validation, stale solver prefixes and unchanged
fallback failures. Existing fault fixtures retain their default assumption
behavior; only the new fixture opts into forwarding backend assumptions.
