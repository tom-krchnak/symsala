add_unit_test(exec-path-cond path_cond_test.cpp)
add_unit_test(exec-path-sharing path_sharing_test.cpp)
target_sources(exec-path-sharing-test PRIVATE fixture/path_allocations.cpp)
add_unit_test(exec-frame-sharing frame_sharing_test.cpp)
target_sources(exec-frame-sharing-test PRIVATE
    frame_sharing_failure_test.cpp
    frame_memory_test.cpp
    frame_header_test.cpp
    fixture/path_allocations.cpp)
set_source_files_properties(frame_header_test.cpp
    PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON
        SKIP_UNITY_BUILD_INCLUSION ON
)
add_unit_test(exec-path-feasibility path_feasibility_test.cpp)
add_unit_test(exec-queries queries_test.cpp)
target_sources(exec-queries-test PRIVATE branch_queries_test.cpp)
add_unit_test(exec-range-facts range_facts_test.cpp)
add_unit_test(exec-branch-fold branch_fold_test.cpp)
target_sources(exec-branch-fold-test PRIVATE branch_folder_test.cpp fold_symbols_test.cpp)
add_unit_test(exec-predicate-fold predicate_fold_test.cpp)
target_sources(exec-predicate-fold-test PRIVATE enum_cache_test.cpp fixture/path_allocations.cpp)
add_unit_test(exec-query-failures query_failure_test.cpp)
add_unit_test(exec-attempt attempt_test.cpp)
target_sources(exec-attempt-test PRIVATE attempt_header_test.cpp)
set_source_files_properties(attempt_header_test.cpp
    PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON
        SKIP_UNITY_BUILD_INCLUSION ON
)
add_unit_test(exec-executor executor_test.cpp)
add_unit_test(exec-constant-initialization constant_initialization_test.cpp)
target_sources(exec-constant-initialization-test PRIVATE fixture/path_allocations.cpp)
add_unit_test(exec-finite-input finite_input_test.cpp)
target_sources(exec-finite-input-test PRIVATE finite_symbols_test.cpp)
add_unit_test(exec-call call_test.cpp)
add_unit_test(exec-external external_test.cpp)
target_sources(exec-external-test PRIVATE external_call_test.cpp)
add_unit_test(exec-external-step external_step_test.cpp)
add_unit_test(exec-external-heap external_heap_test.cpp)
add_unit_test(exec-nondet nondet_test.cpp)
add_unit_test(exec-history history_test.cpp)
target_sources(exec-history-test PRIVATE global_bindings_test.cpp)
add_unit_test(exec-nondet-memory nondet_memory_test.cpp)
add_unit_test(exec-compare compare_test.cpp)
add_unit_test(exec-strings strings_test.cpp)
add_unit_test(exec-string-copy string_copy_test.cpp)
add_unit_test(exec-floating-conversion floating_conversion_test.cpp)
add_unit_test(exec-fpclass fpclass_test.cpp)
add_unit_test(exec-output output_test.cpp)
add_unit_test(exec-malloc malloc_test.cpp)
add_unit_test(exec-alloca alloca_test.cpp)
add_unit_test(exec-stack stack_test.cpp)
add_unit_test(exec-allocation-policy allocation_policy_test.cpp)
add_unit_test(exec-terminal terminal_test.cpp)
add_unit_test(exec-state-lifetime state_lifetime_test.cpp)
target_sources(exec-state-lifetime-test PRIVATE
    summary_header_test.cpp
    fixture/path_allocations.cpp)
set_source_files_properties(summary_header_test.cpp
    PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON
        SKIP_UNITY_BUILD_INCLUSION ON
)
add_unit_test(exec-branch branch_test.cpp)
add_unit_test(exec-memory-step memory_step_test.cpp)
add_unit_test(exec-path-fixed-store path_fixed_store_test.cpp)
add_unit_test(exec-coverage coverage_test.cpp)
add_unit_test(exec-path-fact-branch path_fact_branch_test.cpp)
add_unit_test(exec-lazy-bindings lazy_bindings_test.cpp)
