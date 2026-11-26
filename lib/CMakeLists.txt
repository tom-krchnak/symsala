add_library(symsala-lib)
add_library(symsala::lib ALIAS symsala-lib)

target_compile_definitions(symsala-lib
    PUBLIC
        SYMSALA_ENABLE_STATISTICS=$<BOOL:${SYMSALA_ENABLE_STATISTICS}>
)

target_include_directories(symsala-lib
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
)

add_subdirectory(analysis)
add_subdirectory(core)
add_subdirectory(exec)
add_subdirectory(expr)
add_subdirectory(mem)
add_subdirectory(output)
add_subdirectory(search)
add_subdirectory(smt_be)
add_subdirectory(smt)
add_subdirectory(trace)
add_subdirectory(utils)

target_link_libraries(symsala-lib
    PUBLIC
        sala
        utility
)
