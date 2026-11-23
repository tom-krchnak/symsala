target_sources(symsala-lib
    PRIVATE
        exec.cpp
        exec.hpp
        branch.cpp
        branch.hpp
        state.hpp
        path_cond.hpp
        queries.cpp
        queries.hpp
        memory.cpp
        memory.hpp

        instr/eval.cpp
        instr/eval.hpp
        instr/outcome.hpp
)
