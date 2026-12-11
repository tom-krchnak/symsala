add_unit_test(core-program program_test.cpp)
add_unit_test(core-types types_test.cpp)
target_sources(core-types-test PRIVATE
    types_header_test.cpp
    memory_header_test.cpp)
set_source_files_properties(
    types_header_test.cpp
    memory_header_test.cpp
    external_symbol_header_test.cpp
        PROPERTIES
            SKIP_PRECOMPILE_HEADERS ON
            SKIP_UNITY_BUILD_INCLUSION ON
)
add_unit_test(core-framework framework_test.cpp)
add_unit_test(core-combinations combinations_test.cpp)
add_unit_test(core-test-case test_case_test.cpp)
add_unit_test(core-external-symbol external_symbol_test.cpp)
target_sources(core-external-symbol-test PRIVATE external_symbol_header_test.cpp)
