add_custom_target(sv-benchmarks
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/fetch-sv-benchmarks.cmake"
    COMMENT "Fetch SV-Benchmarks testcomp26 (c/ only) into data/sv-benchmarks"
    USES_TERMINAL
    VERBATIM
)
