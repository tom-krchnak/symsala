#include "trace/recorder.hpp"
#include "mem/data.hpp"
#include "utils/iter.hpp"

#include <boost/json.hpp>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <unistd.h>


namespace sala::sym::trace
{
namespace
{

using boost::json::array;
using boost::json::object;

std::string number( u64 value ) { return std::to_string( value ); }

std::string clipped( std::string_view text )
{
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve( std::min< std::size_t >( text.size(), 256 ) );

    for ( const unsigned char byte : text )
    {
        if ( result.size() + ( byte < 128 ? 1 : 4 ) > 256 )
            break;

        if ( byte < 128 )
            result += char( byte );
        else
        {
            result += "\\x";
            result += hex[ byte >> 4 ];
            result += hex[ byte & 15 ];
        }
    }

    return result;
}

const char *status_name( exec::State::Status status )
{
    using Status = exec::State::Status;
    switch ( status )
    {
        case Status::Running: return "running";
        case Status::Completed: return "completed";
        case Status::Aborted: return "aborted";
        case Status::Covered: return "covered";
        case Status::Infeasible: return "infeasible";
        case Status::Error: return "error";
        case Status::Incomplete: return "incomplete";
    }

    return "invalid";
}

const char *query_name( exec::QueryKind kind )
{
    switch ( kind )
    {
        case exec::QueryKind::MayBeTrue: return "may_be_true";
        case exec::QueryKind::BranchArm: return "branch_arm";
        case exec::QueryKind::GetValue: return "get_value";
        case exec::QueryKind::GetValues: return "get_values";
    }

    return "invalid";
}

const char *outcome_name( exec::QueryOutcome outcome )
{
    using Outcome = exec::QueryOutcome;
    switch ( outcome )
    {
        case Outcome::True: return "true";
        case Outcome::False: return "false";
        case Outcome::Values: return "values";
        case Outcome::Unsatisfiable: return "unsatisfiable";
        case Outcome::Unknown: return "unknown";
        case Outcome::Timeout: return "timeout";
        case Outcome::Unsupported: return "unsupported";
        case Outcome::Failure: return "failure";
    }

    return "invalid";
}

object location( ProgramLocation pc )
{
    return {
        { "function", pc.func },
        { "block", pc.block },
        { "instruction", pc.instr }
    };
}

object expression( const Expr &value )
{
    const auto sort = value.sort();
    object result{
        { "hash", number( value.identity_hash() ) },
        { "op", unsigned( value.op() ) },
        { "kind", unsigned( sort.kind() ) }
    };

    if ( value.is_bv() || value.is_fp() )
        result[ "bits" ] = sort.width();
    if ( value.is_array() )
        result[ "index_bits" ] = sort.index_width();

    return result;
}

array expressions( view< Expr > values )
{
    array result;
    for ( u64 i = 0; i < values.size() && i < 8; ++i )
        result.push_back( expression( values[ i ] ) );

    return result;
}

} // namespace

struct Recorder::Impl
{
    Config config;
    const Program &program;
    int fd = -1;
    int io_error = 0;
    bool encoding_error = false;
    bool finished = false;
    bool truncated = false;
    u64 events = 0;
    u64 observed_events = 0;
    u64 skipped_events = 0;
    u64 query_sequence = 0;
    u64 queries_completed = 0;
    u64 query_time_ns = 0;
    u64 sequence = 0;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    opt< u32 > dispatch;

    Impl( const Config &config, const Program &program,
            std::string_view search, std::string_view target )
        : config( config )
        , program( program )
    {
        config.validate();
        if ( program.num_cpu_bits() != 32 && program.num_cpu_bits() != 64 )
            throw ERROR( "trace requires a 32-bit or 64-bit program" );

        const auto flags = O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC;
        fd = ::open( config.file.c_str(), flags, 0600 );
        if ( fd < 0 )
        {
            throw ERROR( "cannot create trace: ", config.file.string(),
                ": ", std::strerror( errno ) );
        }

        begin( search, target );
    }

    void begin( std::string_view search, std::string_view target ) noexcept
    {
        try
        {
            write( {
                { "type", "run_begin" },
                { "format", "symsala-diagnostic-trace" },
                { "version", 2 },
                { "search", clipped( search ) },
                { "target", clipped( target ) },
                { "pointer_bits", program.num_cpu_bits() },
                { "entry", program.entry_index() },
                { "functions", number( program.functions().size() ) },
                { "event_limit", number( config.max_events ) },
                { "skip_events", number( config.skip_events ) },
                { "partial_history", config.skip_events != 0 },
                { "memory_bytes", config.memory_bytes },
                { "statistics_enabled", Statistics::enabled }
            } );
        }
        catch ( ... )
        {
            encoding_error = true;
        }
    }

    ~Impl() noexcept
    {
        if ( fd >= 0 )
            ::close( fd );
    }

    bool failed() const { return io_error || encoding_error; }

    void write( object record )
    {
        if ( failed() )
            return;

        record[ "seq" ] = number( ++sequence );
        auto bytes = boost::json::serialize( record );
        bytes += '\n';

        std::size_t offset = 0;
        while ( offset < bytes.size() )
        {
            const auto dest = bytes.data() + offset;
            const auto size = bytes.size() - offset;

            const auto count = ::write( fd, dest, size );
            if ( count < 0 && errno == EINTR )
                continue;

            if ( count <= 0 )
            {
                io_error = count == 0 ? EIO : errno;
                return;
            }

            offset += count;
        }
    }

    object progress() const
    {
        const auto elapsed = std::chrono::duration_cast< std::chrono::nanoseconds >(
            std::chrono::steady_clock::now() - started ).count();
        return {
            { "elapsed_ns", number( elapsed ) },
            { "queries_started", number( query_sequence ) },
            { "queries_completed", number( queries_completed ) },
            { "query_time_ns", number( query_time_ns ) }
        };
    }

    bool completed_query( u64 elapsed ) noexcept
    {
        const auto maximum = std::numeric_limits< u64 >::max();
        if ( queries_completed == maximum || elapsed > maximum - query_time_ns )
        {
            encoding_error = true;
            return false;
        }
        ++queries_completed;
        query_time_ns += elapsed;
        return true;
    }

    template< typename Build >
    bool event( Build &&build ) noexcept
    {
        if ( failed() || finished )
            return false;

        if ( observed_events == std::numeric_limits< u64 >::max() )
        {
            encoding_error = true;
            return false;
        }

        ++observed_events;
        if ( skipped_events < config.skip_events )
        {
            ++skipped_events;
            return false;
        }

        if ( events >= config.max_events )
        {
            truncated = true;
            return false;
        }

        try
        {
            auto record = build();
            record[ "event" ] = number( observed_events );
            record[ "progress" ] = progress();
            write( std::move( record ) );
            if ( failed() )
                return false;

            ++events;
            return true;
        }
        catch ( ... )
        {
            encoding_error = true;
            return false;
        }
    }

    boost::json::value dispatch_state() const
    {
        return dispatch
            ? boost::json::value( number( *dispatch ) )
            : boost::json::value( nullptr );
    }

    struct MemoryBudget
    {
        u32 bytes;
        u32 variables = 8;
    };

    array memory_cells( const mem::SparsePageStorage &storage, u64 base,
        u64 size, MemoryBudget &budget ) const
    {
        const auto count = std::min< u64 >( budget.bytes, size );
        const auto maximum = std::numeric_limits< u64 >::max()
            >> ( 64 - program.num_cpu_bits() );

        array cells;
        for ( u64 j = 0; j < count && base <= maximum && j <= maximum - base; ++j )
        {
            const auto &byte = storage.read( base + j );
            if ( byte.is_concrete() )
                cells.push_back( byte.concrete() );
            else if ( byte.is_symbolic() )
                cells.push_back( expression( byte.symbolic() ) );
            else
                cells.push_back( nullptr );

            --budget.bytes;
        }

        return cells;
    }

    object memory_variable( const mem::SparsePageStorage &storage,
        std::string_view role, u32 index, const Expr &address, u64 size,
        MemoryBudget &budget ) const
    {
        object variable{
            { "role", clipped( role ) },
            { "index", index }
        };
        const auto base = address.numeral_u64();
        if ( !base )
        {
            variable[ "address" ] = expression( address );
            variable[ "capture" ] = "symbolic address";
        }
        else
        {
            variable[ "address" ] = number( *base );
            auto cells = memory_cells( storage, *base, size, budget );
            variable[ "truncated" ] = size > cells.size();
            variable[ "cells" ] = std::move( cells );
        }

        return variable;
    }

    template< typename Definitions, typename Address >
    void capture_variables( array &variables, const mem::SparsePageStorage &storage,
        std::string_view role, u64 count, const Definitions &defs,
        Address &&address, MemoryBudget &budget ) const
    {
        for ( u32 i = 0; i < count && i < defs.size()
            && budget.bytes && budget.variables; ++i, --budget.variables )
        {
            variables.push_back( memory_variable( storage, role, i,
                address( i ), defs[ i ].num_bytes(), budget ) );
        }
    }

    array frame_variables( const exec::State &state,
        const mem::SparsePageStorage &storage ) const
    {
        array variables;
        if ( state.frames.empty() || !state.frame().bindings
            || state.frame().loc.func >= program.functions().size() )
            return variables;

        const auto &frame = state.frame();
        const auto &function = program.function( frame.loc.func );
        MemoryBudget budget{ config.memory_bytes };

        capture_variables( variables, storage, "local",
            frame.addresses().local_count(), function.local_variables(),
            [ & ]( u32 index ) -> const Expr &
                { return frame.local_address( index ); }, budget );

        capture_variables( variables, storage, "parameter",
            frame.addresses().parameter_count(), function.parameters(),
            [ & ]( u32 index ) -> const Expr &
                { return frame.parameter_address( index ); }, budget );

        return variables;
    }

    object memory( const exec::State &state ) const
    {
        if ( !state.mem.has_storage() )
            return { { "storage", "released" } };

        const auto &data = mem::memory_data( state.mem );
        const bool is_concrete = data.allocator.is_concrete();
        const auto backing = data.storage.is_array() ? "array"
            : ( data.storage.is_pages() ? "pages" : "objects" );
        object result{
            { "storage", backing },
            { "allocator", is_concrete ? "concrete" : "symbolic" },
            { "allocations", number( data.allocator.size() ) }
        };

        if ( !config.memory_bytes )
            return result;

        if ( !data.storage.is_pages() )
        {
            result[ "capture" ] = data.storage.is_array()
                ? "array bytes unavailable without evaluation"
                : "object-local bytes unavailable without evaluation";
            return result;
        }

        result[ "capture" ] = "raw frame backing, not an access-permission proof";
        result[ "variables" ] = frame_variables( state, data.storage.pages() );

        return result;
    }

    object frame_snapshot( const exec::Frame &frame ) const
    {
        object result{
            { "pc", location( frame.loc ) },
            { "scope", number( frame.scope ) }
        };

        if ( frame.loc.func >= program.functions().size() )
            return result;

        const auto &function = program.function( frame.loc.func );
        result[ "name" ] = clipped( function.name() );

        const auto &blocks = function.basic_blocks();
        if ( frame.loc.block >= blocks.size() )
            return result;

        const auto &instr_size = blocks[ frame.loc.block ].instructions().size();
        if ( frame.loc.instr >= instr_size )
            return result;

        result[ "opcode" ] = unsigned( program.instr( frame.loc ).opcode() );
        return result;
    }

    array frame_snapshots( const exec::State &state ) const
    {
        array frames;
        for ( const auto &frame : util::reversed( state.frames ) )
        {
            frames.push_back( frame_snapshot( frame ) );
            if ( frames.size() == 8 )
                break;
        }

        return frames;
    }

    object snapshot( const exec::State &state ) const
    {
        const auto path = state.path_cond.constraints();
        const auto count = std::min< std::size_t >( path.size(), 8 );

        object result{
            { "state", number( state.id ) },
            { "depth", number( state.depth ) },
            { "status", status_name( state.status() ) },
            { "frame_count", number( state.frames.size() ) },
            { "input_events", number( state.inputs.size() ) },
            { "frames", frame_snapshots( state ) },
            { "constraint_count", number( path.size() ) },
            { "constraints", expressions( path.last( count ) ) },
            { "memory", memory( state ) }
        };

        if ( state.external )
        {
            object scan{ { "offset", number( state.external->offset() ) } };
            scan[ "family" ] = state.external->is_string() ? "string"
                : state.external->is_copy() ? "copy" : "print";
            result[ "external" ] = std::move( scan );
        }

        if ( state.terminal )
        {
            result[ "reason" ] = clipped( state.terminal->error.reason() );
            if ( state.terminal->location )
                result[ "terminal_pc" ] = location( *state.terminal->location );
        }

        return result;
    }
};

Recorder::Recorder( const Config &config, const Program &program,
        std::string_view search, std::string_view target )
    : _impl( std::make_unique< Impl >( config, program, search, target ) )
{}

Recorder::~Recorder() noexcept = default;

void Recorder::created( const exec::State &state ) noexcept
{
    _impl->event( [ & ]
    {
        return object{
            { "type", "state_created" },
            { "state", number( state.id ) }
        };
    } );
}

void Recorder::forked( const exec::State &parent,
    const exec::State &child ) noexcept
{
    _impl->event( [ & ]
    {
        return object{
            { "type", "fork" },
            { "parent", number( parent.id ) },
            { "state", number( child.id ) },
            { "depth", number( child.depth ) }
        };
    } );
}

void Recorder::transitioned( const exec::State &state,
    exec::State::Status previous ) noexcept
{
    _impl->event( [ & ]
    {
        auto record = _impl->snapshot( state );
        record[ "type" ] = "state_status";
        record[ "previous" ] = status_name( previous );

        return record;
    } );
}

void Recorder::selected( const exec::State &state, u64 pending_after ) noexcept
{
    _impl->dispatch = state.id;
    _impl->event( [ & ]
    {
        auto record = _impl->snapshot( state );
        record[ "type" ] = "select";
        record[ "pending_after" ] = number( pending_after );

        return record;
    } );
}

void Recorder::enqueued( const exec::State &state, u64 pending_after ) noexcept
{
    _impl->event( [ & ]
    {
        auto record = _impl->snapshot( state );
        record[ "type" ] = "enqueue";
        record[ "pending_after" ] = number( pending_after );

        return record;
    } );
}

exec::QueryToken Recorder::query_started( exec::QueryKind kind,
    view< Expr > terms, u64 assumptions ) noexcept
{
    if ( _impl->query_sequence == std::numeric_limits< u64 >::max() )
    {
        _impl->encoding_error = true;
        return {};
    }

    exec::QueryToken token{ .id = ++_impl->query_sequence };
    token.start_recorded = _impl->event( [ & ]
    {
        return object{
            { "type", "query_start" },
            { "query", number( token.id ) },
            { "kind", query_name( kind ) },
            { "assumptions", number( assumptions ) },
            { "term_count", number( terms.size() ) },
            { "dispatch_state", _impl->dispatch_state() },
            { "terms", expressions( terms ) }
        };
    } );

    return token;
}

void Recorder::query( const exec::QueryObservation &query ) noexcept
{
    if ( !_impl->completed_query( query.elapsed_ns ) )
        return;

    _impl->event( [ & ]
    {
        object record{
            { "type", "query_end" },
            { "query", number( query.token.id ) },
            { "start_recorded", query.token.start_recorded },
            { "kind", query_name( query.kind ) },
            { "outcome", outcome_name( query.outcome ) },
            { "elapsed_ns", number( query.elapsed_ns ) },
            { "assumptions", number( query.assumptions ) },
            { "term_count", number( query.terms.size() ) },
            { "reason", clipped( query.reason ) },
            { "dispatch_state", _impl->dispatch_state() },
            { "terms", expressions( query.terms ) }
        };

        return record;
    } );
}

void Recorder::finish( std::string_view result, const Statistics &stats,
    std::string_view reason ) noexcept
{
    if ( _impl->finished )
        return;

    _impl->finished = true;
    try
    {
        _impl->write( {
            { "type", "run_end" },
            { "result", clipped( result ) },
            { "reason", clipped( reason ) },
            { "events", number( _impl->events ) },
            { "observed_events", number( _impl->observed_events ) },
            { "skipped_events", number( _impl->skipped_events ) },
            { "truncated", _impl->truncated },
            { "instructions", number( stats.eval.instructions ) },
            { "queries", number( stats.solver.queries ) },
            { "progress", _impl->progress() }
        } );
    }
    catch ( ... )
    {
        _impl->encoding_error = true;
    }
    if ( _impl->fd >= 0 )
    {
        if ( ::close( _impl->fd ) < 0 && !_impl->failed() )
            _impl->io_error = errno;

        _impl->fd = -1;
    }
}

const char *Recorder::error() const noexcept
{
    if ( _impl->io_error )
        return std::strerror( _impl->io_error );

    return _impl->encoding_error ? "trace serialization failed" : nullptr;
}

} // namespace sala::sym::trace
