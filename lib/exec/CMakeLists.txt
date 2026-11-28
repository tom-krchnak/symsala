target_sources(symsala-lib
    PRIVATE
        branch.cpp
        branch.hpp
        branch_fold.cpp
        compare.cpp
        conversion.cpp
        exec.cpp
        exec.hpp
        external.cpp
        path_cond.hpp
        strings.cpp
        string_copy.cpp
        scan.hpp
        state.hpp

        query/queries.cpp
        query/queries.hpp
        query/range_facts.hpp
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
