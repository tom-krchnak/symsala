add_executable(eval-arithmetic-test
    main.cpp
    arithmetic_test.cpp
    fixture/evaluator.hpp
)

target_link_libraries(eval-arithmetic-test PRIVATE symsala-test-support)

add_test(NAME eval-arithmetic COMMAND eval-arithmetic-test)

add_executable(eval-conversion-test
    main.cpp
    conversion_test.cpp
    fixture/evaluator.hpp
)

target_link_libraries(eval-conversion-test PRIVATE symsala-test-support)

add_test(NAME eval-conversion COMMAND eval-conversion-test)

add_executable(eval-control-test
    main.cpp
    control_test.cpp
    fixture/evaluator.hpp
)

target_link_libraries(eval-control-test PRIVATE symsala-test-support)

add_test(NAME eval-control COMMAND eval-control-test)

add_executable(eval-operand-test
    main.cpp
    operand_test.cpp
    fixture/evaluator.hpp
)

target_link_libraries(eval-operand-test PRIVATE symsala-test-support)

add_test(NAME eval-operand COMMAND eval-operand-test)
