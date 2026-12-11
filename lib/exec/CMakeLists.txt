target_sources(symsala-lib
    PRIVATE
        conversion.cpp
        exec.cpp
        test_generation.cpp
        exec.hpp
        attempt.hpp
        path_cond.hpp
        constraint_history.hpp
        constraint_history.cpp
        state.hpp
        frame_bindings.hpp
        frame_bindings.cpp

        external/call.cpp
        external/input.cpp
        external/compare.cpp
        external/strings.cpp
        external/string_copy.cpp
        external/output.cpp
        external/operation.hpp
        external/step.cpp
        external/step.hpp
        external/scan.hpp
        external/fpclass.hpp
        external/replay.hpp

        branch/transitions.cpp
        branch/transitions.hpp
        branch/fold.cpp
        branch/fold_analysis.hpp
        branch/fold_analysis.cpp
        branch/fold_checks.hpp
        branch/fold_checks.cpp
        branch/enum_fold.hpp
        branch/enum_fold.cpp
        branch/bool_tail.hpp
        branch/bool_tail.cpp
        branch/pure_return.hpp
        branch/pure_return.cpp

        query/queries.cpp
        query/queries.hpp
        query/observer.hpp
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
