target_sources(symsala-lib
    PRIVATE
        search.cpp
        search.hpp
        types.hpp

        finite/decode.cpp
        finite/machine.cpp
        finite/probe.cpp
        dfs.hpp
        bfs.hpp
        progress_astar.hpp
        astar.hpp
        astar.cpp
        target_distances.hpp
        target_distances.cpp
)
