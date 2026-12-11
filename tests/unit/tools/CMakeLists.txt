add_unit_test(symsala-output options_report_test.cpp)
target_sources(symsala-output-test PRIVATE
    finite_input_test.cpp
    "${PROJECT_SOURCE_DIR}/tools/symsala/finite_trial.cpp"
    "${PROJECT_SOURCE_DIR}/tools/symsala/run.cpp"
)
target_include_directories(symsala-output-test PRIVATE "${PROJECT_SOURCE_DIR}/tools/symsala")
