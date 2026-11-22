add_library(symsala-test-support INTERFACE)
target_include_directories(symsala-test-support INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(symsala-test-support INTERFACE symsala::lib)

add_executable(memory-test memory.cpp)
target_link_libraries(memory-test PRIVATE symsala-test-support)
add_test(NAME memory COMMAND memory-test)

add_executable(evaluator-test evaluator.cpp)
target_link_libraries(evaluator-test PRIVATE symsala-test-support)
add_test(NAME evaluator COMMAND evaluator-test)

add_subdirectory(eval)
