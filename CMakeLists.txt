cmake_minimum_required(VERSION 3.30)
project(symsala LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SYMSALA_ENABLE_STATISTICS
    "Collect execution, evaluation, and solver statistics" ON)
option(SYMSALA_ENABLE_INTEGRATION_TESTS
    "Enable C pipeline and TestCoCa integration tests" OFF)

include(CTest)
add_subdirectory(data)
add_subdirectory(deps)
add_subdirectory(lib)
add_subdirectory(tools)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
