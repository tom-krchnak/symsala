target_sources(symsala-lib
    PRIVATE
        allocator.cpp
        allocator.hpp
        error.hpp
        memory.cpp
        memory.hpp
        outcome.hpp
        state.hpp
        step.hpp
        data.hpp
        types.hpp

        storage/byte.hpp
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
