add_library(symsala-test-support INTERFACE)
target_include_directories(symsala-test-support INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(symsala-test-support INTERFACE symsala::lib)

function(add_unit_test name source)
    set(target "${name}-test")

    add_executable(${target}
        "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
        "${source}"
    )

    target_link_libraries(${target} PRIVATE symsala-test-support)

    add_test(NAME "${name}" COMMAND ${target})
    set_tests_properties("${name}" PROPERTIES LABELS unit)
endfunction()

add_subdirectory(core)
add_subdirectory(eval)
add_subdirectory(exec)
add_subdirectory(expr)
add_subdirectory(mem)
add_subdirectory(search)
add_subdirectory(tools)
add_subdirectory(trace)
add_subdirectory(utils)

add_custom_target(symsala-unit-tests
    DEPENDS
        core-program-test
        core-types-test
        core-framework-test
        core-combinations-test
        core-test-case-test
        core-external-symbol-test
        eval-arithmetic-test
        eval-path-division-test
        eval-native-test
        eval-floating-test
        eval-conversion-test
        eval-control-test
        eval-operand-test

        exec-path-cond-test
        exec-path-sharing-test
        exec-frame-sharing-test
        exec-path-feasibility-test
        exec-queries-test
        exec-range-facts-test
        exec-branch-fold-test
        exec-predicate-fold-test
        exec-query-failures-test
        exec-attempt-test
        exec-executor-test
        exec-constant-initialization-test
        exec-finite-input-test
        exec-call-test
        exec-external-test
        exec-external-step-test
        exec-external-heap-test
        exec-nondet-test
        exec-history-test
        exec-nondet-memory-test
        exec-compare-test
        exec-strings-test
        exec-string-copy-test
        exec-floating-conversion-test
        exec-fpclass-test
        exec-output-test
        exec-malloc-test
        exec-alloca-test
        exec-stack-test
        exec-allocation-policy-test
        exec-terminal-test
        exec-state-lifetime-test
        exec-path-fact-branch-test
        exec-lazy-bindings-test
        exec-branch-test
        exec-memory-step-test
        exec-path-fixed-store-test
        exec-coverage-test

        expr-helpers-test
        expr-construction-test
        expr-floating-test
        expr-simplify-cache-test
        expr-division-seed-test

        mem-allocator-test
        mem-metadata-test
        mem-deallocate-test
        mem-retire-test
        mem-copy-test
        mem-access-test
        mem-initialize-bytes-test
        mem-fast-paths-test
        mem-snapshot-test
        mem-fixture-helpers-test
        mem-object-storage-test
        mem-symbolic-pointer-test
        mem-symbolic-bulk-test
        mem-fill-test
        mem-symbolize-test
        mem-reallocate-test
        mem-symbolic-reallocate-test
        mem-array-storage-test
        mem-symbolic-allocator-test

        search-bfs-test
        search-astar-test
        search-scouted-test
        search-astar2-test

        symsala-output-test
        trace-recorder-test
        trace-window-test
        utils-string-test
        utils-chunked-test
)
