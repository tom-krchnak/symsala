add_subdirectory(integration)
add_subdirectory(unit)

add_custom_target(symsala-tests
    DEPENDS
        eval-arithmetic-test
        eval-conversion-test
        eval-control-test
        eval-operand-test
        mem-allocator-test
        mem-deallocate-test
        mem-retire-test
        mem-copy-test
        mem-access-test
        mem-fill-test
        mem-symbolize-test
        mem-reallocate-test
)
