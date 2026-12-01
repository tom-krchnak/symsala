target_sources(symsala-lib
    PRIVATE
        compare.cpp
        conversion.cpp
        exec.cpp
        exec.hpp
        external.cpp
        fpclass.hpp
        path_cond.hpp
        strings.cpp
        string_copy.cpp
        scan.hpp
        state.hpp

        branch/transitions.cpp
        branch/transitions.hpp
        branch/fold.cpp
        branch/fold_analysis.hpp
        branch/fold_analysis.cpp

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
