add_subdirectory(integration)
add_subdirectory(unit)

add_custom_target(symsala-tests
    DEPENDS
        eval-arithmetic-test
)
