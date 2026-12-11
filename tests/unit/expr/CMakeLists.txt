add_unit_test(expr-helpers helpers_test.cpp)
target_sources(expr-helpers-test PRIVATE sort_test.cpp)
add_unit_test(expr-construction construction_test.cpp)
target_sources(expr-construction-test PRIVATE
    context_header_test.cpp
    ../exec/fixture/path_allocations.cpp)
set_source_files_properties(context_header_test.cpp
    PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON
        SKIP_UNITY_BUILD_INCLUSION ON
)
add_unit_test(expr-floating floating_test.cpp)
add_unit_test(expr-simplify-cache simplify_cache_test.cpp)
add_unit_test(expr-division-seed division_seed_test.cpp)
