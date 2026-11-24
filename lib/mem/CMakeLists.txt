target_sources(symsala-lib
    PRIVATE
        allocator.cpp
        allocator.hpp
        error.hpp
        outcome.hpp
        types.hpp
        memory.cpp
        memory.hpp
        state.cpp
        state.hpp
        step.hpp
        storage.hpp

        storage/pages.hpp

        ops/ops.hpp
        ops/allocate.hpp
        ops/deallocate.hpp
        ops/reallocate.hpp
        ops/copy.hpp
        ops/fill.hpp
        ops/symbolize.hpp
        ops/load.hpp
        ops/store.hpp
        ops/utils.hpp
)
