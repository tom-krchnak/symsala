add_library(symsala-test-support INTERFACE)
target_include_directories(symsala-test-support INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(symsala-test-support INTERFACE symsala::lib)

add_subdirectory(eval)
add_subdirectory(mem)
