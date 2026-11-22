add_executable(eval-arithmetic-test
    main.cpp
    arithmetic_test.cpp
    fixture.hpp
)

target_link_libraries(eval-arithmetic-test PRIVATE symsala-test-support)

add_test(NAME eval-arithmetic COMMAND eval-arithmetic-test)
