add_executable(mem-allocator-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    allocator_test.cpp
    fixture/allocator.hpp
)

target_link_libraries(mem-allocator-test PRIVATE symsala-test-support)

add_test(NAME mem-allocator COMMAND mem-allocator-test)

add_executable(mem-deallocate-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    deallocate_test.cpp
    fixture/memory.hpp
)

target_link_libraries(mem-deallocate-test PRIVATE symsala-test-support)

add_test(NAME mem-deallocate COMMAND mem-deallocate-test)

add_executable(mem-retire-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    retire_test.cpp
    fixture/memory.hpp
)

target_link_libraries(mem-retire-test PRIVATE symsala-test-support)

add_test(NAME mem-retire COMMAND mem-retire-test)

add_executable(mem-copy-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    copy_test.cpp
    fixture/memory.hpp
)

target_link_libraries(mem-copy-test PRIVATE symsala-test-support)

add_test(NAME mem-copy COMMAND mem-copy-test)

add_executable(mem-access-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    access_test.cpp
    fixture/memory.hpp
)

target_link_libraries(mem-access-test PRIVATE symsala-test-support)

add_test(NAME mem-access COMMAND mem-access-test)

add_executable(mem-fill-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    fill_test.cpp
    fixture/memory.hpp
)

target_link_libraries(mem-fill-test PRIVATE symsala-test-support)

add_test(NAME mem-fill COMMAND mem-fill-test)

add_executable(mem-symbolize-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    symbolize_test.cpp
    fixture/memory.hpp
)

target_link_libraries(mem-symbolize-test PRIVATE symsala-test-support)

add_test(NAME mem-symbolize COMMAND mem-symbolize-test)

add_executable(mem-reallocate-test
    "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
    reallocate_test.cpp
    fixture/memory.hpp
)

target_link_libraries(mem-reallocate-test PRIVATE symsala-test-support)

add_test(NAME mem-reallocate COMMAND mem-reallocate-test)
