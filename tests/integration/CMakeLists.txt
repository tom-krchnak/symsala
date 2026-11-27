find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(LLVM 18.1 REQUIRED CONFIG)
set(SYMSALA_TEST_CLANG "${LLVM_TOOLS_BINARY_DIR}/clang")
find_program(SYMSALA_LIT NAMES llvm-lit lit lit.py
    HINTS "${LLVM_TOOLS_BINARY_DIR}" "${LLVM_TOOLS_BINARY_DIR}/../build/utils/lit"
    REQUIRED)

set(SYMSALA_TEST_EXECUTOR "$<TARGET_FILE:symsala>")
set(symsala_lit_suite_dir "${CMAKE_CURRENT_BINARY_DIR}")
if(CMAKE_CONFIGURATION_TYPES)
    string(APPEND symsala_lit_suite_dir "/$<CONFIG>")
endif()
configure_file(lit.site.cfg.py.in lit.site.cfg.py.in @ONLY)
file(GENERATE OUTPUT "${symsala_lit_suite_dir}/lit.site.cfg.py"
    INPUT "${CMAKE_CURRENT_BINARY_DIR}/lit.site.cfg.py.in")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/results")

# Keep lit's RUN/discovery semantics, but expose each source separately in CTest.
# CONFIGURE_DEPENDS automatically picks up newly added cases on the next build.
file(GLOB_RECURSE symsala_integration_sources CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.test")
foreach(source IN LISTS symsala_integration_sources)
    string(REGEX REPLACE "\\.(c|test)$" "" test_name "${source}")
    get_filename_component(category "${source}" DIRECTORY)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/results/${category}")
    add_test(NAME "${test_name}"
        COMMAND "${SYMSALA_LIT}" -v -j1 --timeout 250
            --xunit-xml-output "${CMAKE_CURRENT_BINARY_DIR}/results/${test_name}.xml"
            "${symsala_lit_suite_dir}/${source}")
    set_tests_properties("${test_name}" PROPERTIES
        LABELS "integration;${category}" TIMEOUT 270 RESOURCE_LOCK testcoca)
endforeach()

add_custom_target(symsala-integration-tests DEPENDS symsala salac testcoca)
add_custom_target(check-symsala-integration
    COMMAND "${SYMSALA_LIT}" -v -j4 --timeout 250 --max-time 1800
        "${symsala_lit_suite_dir}"
    DEPENDS symsala-integration-tests
    USES_TERMINAL)
