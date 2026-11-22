target_sources(symsala-lib
    PRIVATE
        memory.cpp
        memory.hpp
        state.cpp
        state.hpp
        step.hpp
        storage.hpp

        storage/pages.hpp

        ops/ops.hpp
        ops/allocate.hpp
        ops/load.hpp
        ops/store.hpp
        ops/utils.hpp
        ops/error.hpp
)
