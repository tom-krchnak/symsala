add_unit_test(utils-string string_test.cpp)
add_unit_test(utils-chunked chunked_test.cpp)
target_sources(utils-chunked-test PRIVATE
    chunked_truncate_test.cpp
    ../exec/fixture/path_allocations.cpp)
