target_sources(symsala-lib
    PRIVATE
        branch.cpp
        branch.hpp
        exec.cpp
        exec.hpp
        external.cpp
        compare.cpp
        strings.cpp
        string_copy.cpp
        scan.hpp
        path_cond.hpp
        state.hpp

        query/queries.cpp
        query/queries.hpp
        query/result.hpp

        mem/memory.cpp
        mem/memory.hpp
        mem/transition.cpp
        mem/transition.hpp

        eval/eval.cpp
        eval/eval.hpp
        eval/floating.cpp
        eval/outcome.hpp
)
