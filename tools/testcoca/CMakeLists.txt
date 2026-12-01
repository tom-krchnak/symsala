include(FetchContent)
include(ExternalProject)

# Upstream defines targets (notably utility) that collide with our dependencies,
# and changes compiler/build settings. Fetch normally, but build in isolation.
FetchContent_Declare(
    testcoca_source
    GIT_REPOSITORY https://github.com/staticafi/TestCoCa.git
    GIT_TAG        31c1972fe826907b6b0eb8bd1110a01f06043de5
    SOURCE_SUBDIR  symsala-no-subdirectory
)
FetchContent_MakeAvailable(testcoca_source)

set(testcoca_dist "${CMAKE_CURRENT_BINARY_DIR}/dist")
ExternalProject_Add(testcoca
    SOURCE_DIR "${testcoca_source_SOURCE_DIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/build"
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    CMAKE_ARGS
        "-DCMAKE_BUILD_TYPE=Release"
        "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
        "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
        "-DCMAKE_INSTALL_PREFIX=${testcoca_dist}"
        "-DLLVM_DIR=${LLVM_DIR}"
        "-DBUILD_LIBS_32_BIT=No"
    INSTALL_BYPRODUCTS "${testcoca_dist}/TestCoCa.py"
    EXCLUDE_FROM_ALL TRUE
)

# Test-Comp includes ILP32 tasks. Upstream builds the 32-bit replay libraries
# separately from its native tools; keep multilib optional for ordinary builds.
ExternalProject_Add(testcoca32
    DEPENDS testcoca
    SOURCE_DIR "${testcoca_source_SOURCE_DIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/build32"
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    CMAKE_ARGS
        "-DCMAKE_BUILD_TYPE=Release"
        "-DCMAKE_INSTALL_PREFIX=${testcoca_dist}"
        "-DLLVM_DIR=${LLVM_DIR}"
        "-DBUILD_LIBS_32_BIT=Yes"
    INSTALL_BYPRODUCTS "${testcoca_dist}/lib32/libtarget_Linux_Release.a"
    EXCLUDE_FROM_ALL TRUE
)

set(SYMSALA_TESTCOCA "${testcoca_dist}/TestCoCa.py" PARENT_SCOPE)
