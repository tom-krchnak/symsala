add_library(symsala-test-support INTERFACE)
target_include_directories(symsala-test-support INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(symsala-test-support INTERFACE symsala::lib)

function(add_unit_test name source)
    set(target "${name}-test")

    add_executable(${target}
        "${PROJECT_SOURCE_DIR}/tests/unit/eval/main.cpp"
        "${source}"
    )

    target_link_libraries(${target} PRIVATE symsala-test-support)

    add_test(NAME "${name}" COMMAND ${target})
endfunction()

add_subdirectory(core)
add_subdirectory(eval)
add_subdirectory(exec)
add_subdirectory(expr)
add_subdirectory(mem)
