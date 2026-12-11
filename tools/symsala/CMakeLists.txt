
add_executable(symsala)

target_sources(symsala
    PRIVATE
        main.cpp
        finite_trial.cpp
        run.cpp
        options.hpp
        report.hpp
        run.hpp
)

target_link_libraries(symsala PRIVATE symsala-lib)
