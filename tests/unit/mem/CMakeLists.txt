add_executable(mem-allocator-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    allocator_test.cpp
    fixture.hpp
)

target_link_libraries(mem-allocator-test PRIVATE symsala-test-support)

add_test(NAME mem-allocator COMMAND mem-allocator-test)
