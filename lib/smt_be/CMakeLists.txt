find_package(PkgConfig REQUIRED)
pkg_check_modules(Z3 REQUIRED IMPORTED_TARGET z3)

target_sources(symsala-lib
    PRIVATE
        model.hpp
        provider.hpp
        solver.hpp
        types.hpp
)

add_subdirectory(z3)

target_link_libraries(symsala-lib PRIVATE PkgConfig::Z3)
