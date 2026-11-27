enable_language(C)
find_package(LLVM 18.1 REQUIRED CONFIG)
find_package(Boost REQUIRED COMPONENTS filesystem json)

include(FetchContent)
FetchContent_Declare(
    libllvmutl
    GIT_REPOSITORY https://github.com/staticafi/libllvmutl.git
    GIT_TAG        main
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(libllvmutl)

target_include_directories(llvmutl PUBLIC
    "${libllvmutl_SOURCE_DIR}/include"
    ${LLVM_INCLUDE_DIRS}
)

target_link_libraries(llvmutl PUBLIC utility LLVM)


set(LLVM_LIST_OF_LIBRARIES_TO_LINK_WITH LLVM)
set(BOOST_LIST_OF_LIBRARIES_TO_LINK_WITH Boost::filesystem Boost::json)

FetchContent_Declare(
    binsalac
    GIT_REPOSITORY https://github.com/staticafi/binsalac.git
    GIT_TAG        fix/symsala
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(binsalac)

foreach(component optimizer llvm2llvm llvm2sala sala2sala)
    target_include_directories(${component} PRIVATE "${binsalac_SOURCE_DIR}")
endforeach()

set(salac_bin_dir "${CMAKE_CURRENT_BINARY_DIR}/bin")

foreach(tool llvm2llvm llvm2sala sala2sala)
    set_target_properties(${tool} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${salac_bin_dir}"
    )
endforeach()

configure_file("${binsalac_SOURCE_DIR}/salac.py" "${salac_bin_dir}/salac.py" COPYONLY)
add_custom_target(salac DEPENDS llvm2llvm llvm2sala sala2sala)

message(STATUS "salac: LLVM ${LLVM_PACKAGE_VERSION} (${LLVM_DIR})")
message(STATUS "salac: matching LLVM tools are in ${LLVM_TOOLS_BINARY_DIR}")
