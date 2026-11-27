add_subdirectory(unit)

if(SYMSALA_ENABLE_INTEGRATION_TESTS)
    add_subdirectory(integration)
endif()
