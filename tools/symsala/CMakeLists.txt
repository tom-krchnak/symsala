
add_executable(symsala)

target_sources(symsala
    PRIVATE
        main.cpp
        finite_trial.cpp
        options.hpp
        report.hpp
)

target_link_libraries(symsala PRIVATE symsala-lib)
