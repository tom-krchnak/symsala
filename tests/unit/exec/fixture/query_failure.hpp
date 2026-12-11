#pragma once

#include "framework.hpp"
#include "exec/query/queries.hpp"
#include "smt/context.hpp"
#include "smt/error.hpp"
#include "utils/string.hpp"

#include <functional>


namespace sala::sym::test
{

enum class QueryStage
{
    None,
    Make,
    Reset,
    Add,
    PrepareTerms,
    PrepareCheck,
    Check,
    FinishCheck,
    ReasonUnknown,
    Model,
    Eval,
};

struct QueryFaults
{
    void hit( QueryStage current )
    {
        if ( before_stage )
            before_stage( current );
        if ( stage != current )
            return;

        if ( skip )
        {
            --skip;
            return;
        }

        stage = QueryStage::None;
        if ( kind == exec::QueryFailureKind::Unsupported )
            throw smt::Unsupported( reason );

        throw smt::BackendFailure( reason );
    }

    std::function< void( QueryStage ) > before_stage;
    std::function< u64( u64 ) > remap_hash;
    QueryStage stage = QueryStage::None;
    exec::QueryFailureKind kind = exec::QueryFailureKind::Failure;
    std::string reason = "injected failure";

    u32 skip = 0;
    bool unknown = false;
    bool assumptions = false;
    opt< u32 > unknown_at;
    u32 checks = 0;
    u32 prepared = 0;
    u32 finished = 0;
    u32 models = 0;

    u32 simplifications = 0;
    u64 retains = 0;
};

struct FaultModel final : smt::backend::Model
{
    FaultModel( QueryFaults &faults, ptr< smt::backend::Model > model )
        : faults( faults ), model( std::move( model ) )
    {}

    smt::ExprHandle eval( smt::ExprHandle expr, bool completion ) const override
    {
        faults.hit( QueryStage::Eval );
        return model->eval( expr, completion );
    }

    QueryFaults &faults;
    ptr< smt::backend::Model > model;
};

struct FaultSolver final : smt::backend::Solver
{
    FaultSolver( QueryFaults &faults, ptr< smt::backend::Solver > solver )
        : faults( faults ), solver( std::move( solver ) )
    {}

    void reset() override
    {
        faults.hit( QueryStage::Reset );
        forced_unknown = false;
        solver->reset();
    }

    void add( smt::ExprHandle assertion ) override
    {
        faults.hit( QueryStage::Add );
        solver->add( assertion );
    }

    void prepare_model_terms( view< smt::ExprHandle > terms ) override
    {
        faults.hit( QueryStage::PrepareTerms );
        solver->prepare_model_terms( terms );
    }

    void prepare_check() override
    {
        ++faults.prepared;
        faults.hit( QueryStage::PrepareCheck );
        solver->prepare_check();
    }

    void finish_check() override
    {
        ++faults.finished;
        faults.hit( QueryStage::FinishCheck );
        solver->finish_check();
    }

    smt::SolverStatus check() override
    {
        faults.hit( QueryStage::Check );
        ++faults.checks;
        forced_unknown = faults.unknown || faults.unknown_at == faults.checks;
        return forced_unknown
            ? smt::SolverStatus::UNKNOWN
            : solver->check();
    }

    bool supports_assumptions() const override
    {
        return faults.assumptions && solver->supports_assumptions();
    }

    smt::SolverStatus check_assuming( smt::ExprHandle condition ) override
    {
        faults.hit( QueryStage::Check );
        ++faults.checks;
        forced_unknown = faults.unknown || faults.unknown_at == faults.checks;
        return forced_unknown
            ? smt::SolverStatus::UNKNOWN
            : solver->check_assuming( condition );
    }

    std::string reason_unknown() const override
    {
        faults.hit( QueryStage::ReasonUnknown );
        return forced_unknown
            ? faults.reason
            : solver->reason_unknown();
    }

    ptr< smt::backend::Model > model() const override
    {
        ++faults.models;
        faults.hit( QueryStage::Model );
        return make_ptr< FaultModel >( faults, solver->model() );
    }

    QueryFaults &faults;
    ptr< smt::backend::Solver > solver;
    bool forced_unknown = false;
};

struct FaultProvider final : smt::backend::Provider
{
    explicit FaultProvider( QueryFaults &faults )
        : faults( faults ), provider( smt::make_z3() )
    {}

    smt::ProviderKind kind() const noexcept override { return provider->kind(); }
    const char *version() const override { return provider->version(); }

    void retain( smt::ExprHandle expr ) noexcept override
    {
        ++faults.retains;
        provider->retain( expr );
    }

    void release( smt::ExprHandle expr ) noexcept override
    {
        provider->release( expr );
    }

    Expr::Sort sort( Expr::Context &ctx, smt::ExprHandle expr ) const override
    {
        return provider->sort( ctx, expr );
    }

    Expr::Op op( smt::ExprHandle expr ) const override { return provider->op( expr ); }
    smt::ExprHandle boolean( bool value ) override { return provider->boolean( value ); }

    smt::ExprHandle numeral( std::string_view value, u32 width ) override
    {
        return provider->numeral( value, width );
    }

    smt::ExprHandle numeral_u64( u64 value, u32 width ) override
    {
        return provider->numeral_u64( value, width );
    }

    smt::ExprHandle symbol( std::string_view name, expr::Sort sort, bool fresh ) override
    {
        return provider->symbol( name, sort, fresh );
    }

    smt::ExprHandle rounding( bool nearest ) override { return provider->rounding( nearest ); }

    smt::ExprHandle make( expr::Op op, view< smt::ExprHandle > args, u64 a, u64 b ) override
    {
        faults.hit( QueryStage::Make );
        return provider->make( op, args, a, b );
    }

    smt::ExprHandle const_array( expr::Sort index, smt::ExprHandle value ) override
    {
        return provider->const_array( index, value );
    }

    smt::ExprHandle simplify_select( smt::ExprHandle array, smt::ExprHandle index ) override
    {
        faults.hit( QueryStage::Make );
        ++faults.simplifications;
        return provider->simplify_select( array, index );
    }

    smt::ExprHandle substitute( smt::ExprHandle term, view< smt::ExprHandle > from,
        view< smt::ExprHandle > to ) override
    {
        faults.hit( QueryStage::Make );
        return provider->substitute( term, from, to );
    }

    smt::ExprHandle range_fill( smt::ExprHandle array, smt::ExprHandle start,
        smt::ExprHandle length, smt::ExprHandle value, opt< u64 > bound ) override
    {
        return provider->range_fill( array, start, length, value, bound );
    }

    smt::ExprHandle range_copy( smt::ExprHandle dest, smt::ExprHandle source,
        smt::ExprHandle length, smt::ExprHandle dst, smt::ExprHandle src,
        opt< u64 > bound ) override
    {
        return provider->range_copy( dest, source, length, dst, src, bound );
    }

    u32 child_count( smt::ExprHandle expr ) const override
    {
        return provider->child_count( expr );
    }

    smt::ExprHandle child( smt::ExprHandle expr, u32 index ) const override
    {
        return provider->child( expr, index );
    }

    u32 param( smt::ExprHandle expr, u32 index ) const override
    {
        return provider->param( expr, index );
    }

    opt< u64 > numeral_u64( smt::ExprHandle expr ) const override
    {
        return provider->numeral_u64( expr );
    }

    std::string numeral_string( smt::ExprHandle expr ) const override
    {
        return provider->numeral_string( expr );
    }

    bool identical( smt::ExprHandle a, smt::ExprHandle b ) const override
    {
        return provider->identical( a, b );
    }

    u64 hash( smt::ExprHandle expr ) const override
    {
        const auto value = provider->hash( expr );
        return faults.remap_hash ? faults.remap_hash( value ) : value;
    }

    std::string display( smt::ExprHandle expr ) const override
    {
        return provider->display( expr );
    }

    smt::ExprHandle simplify( smt::ExprHandle expr, u32 steps ) override
    {
        ++faults.simplifications;
        return provider->simplify( expr, steps );
    }

    ptr< smt::backend::Solver > solver() override
    {
        return make_ptr< FaultSolver >( faults, provider->solver() );
    }

    QueryFaults &faults;
    ptr< smt::backend::Provider > provider;
};

struct QueryFailureFixture
{
    template< typename T >
    void check_failure( const exec::QueryResult< T > &result, exec::QueryFailureKind kind )
    {
        SYMSALA_CHECK( result.is_failure() );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.failure().kind,
            .expected = kind,
        } );
        SYMSALA_CHECK( util::contains( result.failure().reason, faults.reason ) );
    }

    void check_recovered()
    {
        faults.unknown = false;
        const auto result = queries.may_be_true( ctx.bool_val( true ) );

        SYMSALA_CHECK( result.has_value() );
        SYMSALA_CHECK( result.value() );
    }

    QueryFaults faults;
    smt::Context owner{ make_ptr< FaultProvider >( faults ) };
    Expr::Context &ctx = owner.terms();
    Statistics _stats;
    exec::Queries queries{ owner.solvers(), _stats.solver };
};

} // namespace sala::sym::test
