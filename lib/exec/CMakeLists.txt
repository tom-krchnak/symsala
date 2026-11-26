target_sources(symsala-lib
    PRIVATE
        exec.cpp
        exec.hpp
        branch.cpp
        branch.hpp
        state.hpp
        path_cond.hpp

        query/queries.cpp
        query/queries.hpp
        query/result.hpp

        mem/memory.cpp
        mem/memory.hpp
        mem/transition.cpp
        mem/transition.hpp

        eval/eval.cpp
        eval/eval.hpp
        eval/outcome.hpp
)
