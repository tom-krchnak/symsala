#pragma once

#include "core/program.hpp"

#include <array>
#include <vector>


namespace sala::sym::exec
{

struct BranchFoldAnalysis
{
    struct Shape
    {
        std::array< u32, 2 > arms;
        std::array< u32, 2 > edges;
        u32 join;
        u32 destination;
        u64 cost;
    };

    explicit BranchFoldAnalysis( const Program &program )
        : _program( program )
        , _folds( program.functions().size() )
        , _mentions( program.functions().size() )
        , _observers( program.functions().size() )
    {}

    opt< Shape > find( ProgramLocation );

private:

    struct CachedFold
    {
        bool analyzed = false;
        bool rejected = false;
        Shape shape{};
    };

    struct ArmFacts
    {
        std::vector< u32 > destinations;
        std::vector< u32 > mentions;
        u64 cost = 0;
    };

    const Program &_program;

    std::vector< std::vector< CachedFold > > _folds;
    std::vector< std::vector< u64 > > _mentions;
    std::vector< bool > _indirect_functions;

    std::vector< std::vector< bool > > _observers;

    opt< Shape > recognize( ProgramLocation );
    opt< Shape > recognize_shape( ProgramLocation ) const;
    bool valid_instruction( u32 function, const Instr & ) const;
    bool inspect_block( u32 function, u32 block, ArmFacts & ) const;
    bool count_local_mentions( u32 function );
    bool reads_incoming( u32 function, u32 block, u32 local, bool &defined ) const;
    bool private_temporaries( u32 function, const Shape &,
        const std::array< ArmFacts, 2 > & );

    bool indirect_read( const Instr & ) const;
    bool direct_object_read( u32 function, const sala::BasicBlock &,
        std::size_t index ) const;
    bool block_reads_indirectly( u32 function, const sala::BasicBlock & ) const;
    void analyze_indirect_functions();
    void analyze_observers( u32 function );
    bool observable_from( u32 function, u32 block );
};

} // namespace sala::sym::exec
