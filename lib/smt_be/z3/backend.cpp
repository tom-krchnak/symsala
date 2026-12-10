#include "smt_be/provider.hpp"
#include "smt_be/z3/array_reader.hpp"
#include "smt_be/z3/simplify_cache.hpp"
#include "smt_be/z3/solver.hpp"

#include <algorithm>
#include <limits>
#include <vector>


namespace sala::sym::smt
{

struct Z3_Backend final : backend::Provider
{
    ProviderKind kind() const noexcept override
    {
        return ProviderKind::Z3;
    }

    const char *version() const override
    {
        return Z3_get_full_version();
    }

    void retain( ExprHandle h ) noexcept override
    {
        Z3_inc_ref( _ctx, ast( h ) );
    }

    void release( ExprHandle h ) noexcept override
    {
        Z3_dec_ref( _ctx, ast( h ) );
    }

    Expr::Sort sort( Expr::Context &owner, ExprHandle h ) const override
    {
        const Z3_sort native = Z3_get_sort( _ctx, ast( h ) );

        switch ( Z3_get_sort_kind( _ctx, native ) )
        {
            case Z3_BOOL_SORT:
            {
                return owner.bool_sort();
            }
            case Z3_BV_SORT:
            {
                auto width = Z3_get_bv_sort_size( _ctx, native );
                return owner.bv_sort( width );
            }
            case Z3_FLOATING_POINT_SORT:
            {
                return owner.fp_sort( Z3_fpa_get_ebits( _ctx, native ),
                    Z3_fpa_get_sbits( _ctx, native ) );
            }
            case Z3_ROUNDING_MODE_SORT:
            {
                return owner.rounding_sort();
            }
            case Z3_ARRAY_SORT:
            {
                const Z3_sort domain = Z3_get_array_sort_domain( _ctx, native );
                const Z3_sort range = Z3_get_array_sort_range( _ctx, native );

                if ( Z3_get_sort_kind( _ctx, domain ) != Z3_BV_SORT )
                    throw Unsupported( "array index must be BV" );

                auto width = Z3_get_bv_sort_size( _ctx, domain );
                Expr::Sort element = [ &, this ]()
                {
                    auto kind = Z3_get_sort_kind( _ctx, range );

                    if ( kind == Z3_BOOL_SORT )
                        return owner.bool_sort();

                    if ( kind == Z3_BV_SORT )
                        return owner.bv_sort( Z3_get_bv_sort_size( _ctx, range ) );

                    throw Unsupported( "array element must be Bool/BV" );
                }();

                return owner.array_sort( owner.bv_sort( width ), element );
            }

            default: throw Unsupported( "z3 expression sort"
                "is not supported by neutral facade" );
        }
    }

    ExprHandle boolean( bool value ) override
    {
        return own( value ? Z3_mk_true( _ctx ) : Z3_mk_false( _ctx ) );
    }

    ExprHandle numeral( std::string_view decimal, u32 width ) override
    {
        ASSERT( width != 0 );

        auto sort = Z3_mk_bv_sort( _ctx, width );
        return own( Z3_mk_numeral( _ctx, decimal.data(), sort ) );
    }

    ExprHandle numeral_u64( u64 value, u32 width ) override
    {
        ASSERT( width != 0 );

        auto sort = Z3_mk_bv_sort( _ctx, width );
        return own( Z3_mk_unsigned_int64( _ctx, value, sort ) );
    }

    ExprHandle symbol( std::string_view name, Expr::Sort sort, bool fresh ) override
    {
        Z3_sort native = native_sort( sort );

        if ( fresh )
            return own( Z3_mk_fresh_const( _ctx, name.data(), native ) );

        auto symbol = Z3_mk_string_symbol( _ctx, name.data() );
        return own( Z3_mk_const( _ctx, symbol, native ) );
    }

    ExprHandle rounding( bool nearest ) override
    {
        return own( nearest ? Z3_mk_fpa_rne( _ctx ) : Z3_mk_fpa_rtz( _ctx ) );
    }

    ExprHandle const_array( Expr::Sort index, ExprHandle value ) override
    {
        auto sort = native_sort( index );
        return own( Z3_mk_const_array( _ctx, sort, ast( value ) ) );
    }


    ExprHandle simplify_select( ExprHandle array, ExprHandle index ) override
    {
        try
        {
            const z3::expr root( _context, ast( array ) );
            const z3::expr at( _context, ast( index ) );
            return own( _array_reader.select( root, at ).simplify() );
        }
        catch ( const z3::exception &error )
        {
            throw BackendFailure( error.what() );
        }
    }

    ExprHandle substitute( ExprHandle term, view< ExprHandle > from,
        view< ExprHandle > to ) override
    {
        ASSERT( from.size() == to.size() );
        ASSERT( from.size() <= std::numeric_limits< u32 >::max() );

        std::vector< Z3_ast > sources, replacements;
        for ( u64 i = 0; i < from.size(); ++i )
        {
            sources.push_back( ast( from[ i ] ) );
            replacements.push_back( ast( to[ i ] ) );
        }

        return own( Z3_substitute( _ctx, ast( term ), from.size(),
            sources.data(), replacements.data() ) );
    }

    z3::expr range_guard( const z3::expr &index, const z3::expr &start,
        const z3::expr &length )
    {
        const auto bits = index.get_sort().bv_size();
        const auto length_bits = length.get_sort().bv_size();
        const auto maximum = std::max( bits, length_bits );

        ASSERT( maximum < std::numeric_limits< u32 >::max() );

        const auto wide = maximum + 1;
        const auto at = z3::zext( index, wide - bits );
        const auto begin = z3::zext( start, wide - bits );
        const auto size = z3::zext( length, wide - length_bits );

        return z3::uge( at, begin ) && z3::ult( at, begin + size );
    }

    ExprHandle range_fill( ExprHandle array, ExprHandle start, ExprHandle length,
        ExprHandle value, opt< u64 > ) override
    {
        const z3::expr old( _context, ast( array ) );
        const z3::expr begin( _context, ast( start ) );
        const z3::expr size( _context, ast( length ) );

        const z3::expr val( _context, ast( value ) );

        if ( const auto count = numeral_u64( length ); count && *count <= 16 )
        {
            auto updated = old;

            for ( u64 i = 0; i < *count; ++i )
            {
                const auto width = begin.get_sort().bv_size();
                const auto at = begin + _context.bv_val( i, width );
                updated = z3::ite( z3::uge( at, begin ),
                    z3::store( updated, at, val ), updated );
            }

            return own( updated );
        }

        const z3::expr at( _context, Z3_mk_fresh_const( _ctx, "range_index",
            Z3_get_array_sort_domain( _ctx, old.get_sort() ) ) );

        return own( z3::lambda( at, z3::ite( range_guard( at, begin, size ),
            val, z3::select( old, at ) ) ) );
    }

    ExprHandle range_copy( ExprHandle dest, ExprHandle source, ExprHandle length,
        ExprHandle dst_start, ExprHandle src_start, opt< u64 > ) override
    {
        const z3::expr old_dest( _context, ast( dest ) );
        const z3::expr old_source( _context, ast( source ) );
        const z3::expr dst( _context, ast( dst_start ) );
        const z3::expr src( _context, ast( src_start ) );

        const z3::expr size( _context, ast( length ) );

        if ( const auto count = numeral_u64( length ); count && *count <= 16 )
        {
            auto updated = old_dest;

            for ( u64 i = 0; i < *count; ++i )
            {
                const auto width = dst.get_sort().bv_size();
                const auto offset = _context.bv_val( i, width );
                const auto at = dst + offset;
                const auto value = z3::select( old_source, src + offset );
                updated = z3::ite( z3::uge( at, dst ),
                    z3::store( updated, at, value ), updated );
            }

            return own( updated );
        }

        const z3::expr at( _context, Z3_mk_fresh_const( _ctx, "range_index",
            Z3_get_array_sort_domain( _ctx, old_dest.get_sort() ) ) );

        const auto value = z3::select( old_source, src + ( at - dst ) );

        return own( z3::lambda( at, z3::ite( range_guard( at, dst, size ),
            value, z3::select( old_dest, at ) ) ) );
    }

    ExprHandle make( Expr::Op op, view< ExprHandle > args, u64 p0, u64 p1 ) override
    {
        ASSERT( p0 <= std::numeric_limits< u32 >::max() );
        ASSERT( p1 <= std::numeric_limits< u32 >::max() );

        return own( make_ast( op, args, p0, p1 ) );
    }

    Expr::Op op( ExprHandle h ) const override
    {
        const Z3_ast term = ast( h );
        switch ( Z3_get_ast_kind( _ctx, term ) )
        {
            case Z3_NUMERAL_AST:
            {
                auto sort = Z3_get_sort( _ctx, term );
                auto kind = Z3_get_sort_kind( _ctx, sort );

                return kind == Z3_ROUNDING_MODE_SORT
                    ? Expr::Op::Unknown : Expr::Op::Numeral;
            }
            case Z3_QUANTIFIER_AST: return Expr::Op::Unknown;
            case Z3_APP_AST:        break;
            default:                return Expr::Op::Unknown;
        }

        const Z3_app app = Z3_to_app( _ctx, term );

        switch ( Z3_get_decl_kind( _ctx, Z3_get_app_decl( _ctx, app ) ) )
        {
            case Z3_OP_TRUE:            return Expr::Op::True;
            case Z3_OP_FALSE:           return Expr::Op::False;
            case Z3_OP_BNUM:
            case Z3_OP_BIT0:
            case Z3_OP_BIT1:            return Expr::Op::Numeral;
            case Z3_OP_UNINTERPRETED:   return Expr::Op::Symbol;
            case Z3_OP_NOT:             return Expr::Op::Not;
            case Z3_OP_AND:             return Expr::Op::And;
            case Z3_OP_OR:              return Expr::Op::Or;
            case Z3_OP_XOR:             return Expr::Op::Xor;
            case Z3_OP_IMPLIES:         return Expr::Op::Implies;
            case Z3_OP_EQ:              return Expr::Op::Eq;
            case Z3_OP_DISTINCT:        return Expr::Op::Distinct;
            case Z3_OP_ITE:             return Expr::Op::Ite;
            case Z3_OP_BADD:            return Expr::Op::Add;
            case Z3_OP_BSUB:            return Expr::Op::Sub;
            case Z3_OP_BMUL:            return Expr::Op::Mul;
            case Z3_OP_BUDIV:           return Expr::Op::UDiv;
            case Z3_OP_BSDIV:
            case Z3_OP_BSDIV_I:         return Expr::Op::SDiv;
            case Z3_OP_BUREM:           return Expr::Op::URem;
            case Z3_OP_BSREM:           return Expr::Op::SRem;
            case Z3_OP_BNEG:            return Expr::Op::Neg;
            case Z3_OP_BAND:            return Expr::Op::BVAnd;
            case Z3_OP_BOR:             return Expr::Op::BVOr;
            case Z3_OP_BXOR:            return Expr::Op::BVXor;
            case Z3_OP_BNOT:            return Expr::Op::BVNot;
            case Z3_OP_BSHL:            return Expr::Op::Shl;
            case Z3_OP_BLSHR:           return Expr::Op::LShr;
            case Z3_OP_BASHR:           return Expr::Op::AShr;
            case Z3_OP_ULT:             return Expr::Op::Ult;
            case Z3_OP_ULEQ:            return Expr::Op::Ule;
            case Z3_OP_UGT:             return Expr::Op::Ugt;
            case Z3_OP_UGEQ:            return Expr::Op::Uge;
            case Z3_OP_SLT:             return Expr::Op::Slt;
            case Z3_OP_SLEQ:            return Expr::Op::Sle;
            case Z3_OP_SGT:             return Expr::Op::Sgt;
            case Z3_OP_SGEQ:            return Expr::Op::Sge;
            case Z3_OP_EXTRACT:         return Expr::Op::Extract;
            case Z3_OP_ZERO_EXT:        return Expr::Op::ZExt;
            case Z3_OP_SIGN_EXT:        return Expr::Op::SExt;
            case Z3_OP_CONCAT:          return Expr::Op::Concat;
            case Z3_OP_SELECT:          return Expr::Op::Select;
            case Z3_OP_STORE:           return Expr::Op::Store;
            case Z3_OP_CONST_ARRAY:     return Expr::Op::ConstArray;
            case Z3_OP_FPA_ADD:         return Expr::Op::FpAdd;
            case Z3_OP_FPA_SUB:         return Expr::Op::FpSub;
            case Z3_OP_FPA_MUL:         return Expr::Op::FpMul;
            case Z3_OP_FPA_DIV:         return Expr::Op::FpDiv;
            case Z3_OP_FPA_EQ:          return Expr::Op::FpEq;
            case Z3_OP_FPA_LT:          return Expr::Op::FpLt;
            case Z3_OP_FPA_LE:          return Expr::Op::FpLe;
            case Z3_OP_FPA_GT:          return Expr::Op::FpGt;
            case Z3_OP_FPA_GE:          return Expr::Op::FpGe;
            case Z3_OP_FPA_IS_NAN:      return Expr::Op::FpIsNaN;
            case Z3_OP_FPA_TO_IEEE_BV:  return Expr::Op::FpToBits;
            case Z3_OP_FPA_TO_FP:
            {
                const auto count = Z3_get_app_num_args( _ctx, app );
                if ( count != 1 && count != 2 )
                    return Expr::Op::Unknown;

                const auto source = Z3_get_sort_kind( _ctx, Z3_get_sort(
                    _ctx, Z3_get_app_arg( _ctx, app, count - 1 ) ) );
                if ( count == 1 )
                {
                    return source == Z3_BV_SORT
                        ? Expr::Op::FpFromBits : Expr::Op::Unknown;
                }

                if ( source == Z3_BV_SORT )
                    return Expr::Op::FpFromSBV;

                return source == Z3_FLOATING_POINT_SORT
                    ? Expr::Op::FpToFp : Expr::Op::Unknown;
            }
            case Z3_OP_FPA_TO_FP_UNSIGNED:     return Expr::Op::FpFromUBV;
            case Z3_OP_FPA_ROUND_TO_INTEGRAL:  return Expr::Op::FpRound;
            case Z3_OP_FPA_TO_SBV:             return Expr::Op::FpToSBV;
            case Z3_OP_FPA_TO_UBV:             return Expr::Op::FpToUBV;

            default: return Expr::Op::Unknown;
        }
    }

    unsigned child_count( ExprHandle h ) const override
    {
        if ( Z3_get_ast_kind( _ctx, ast( h ) ) == Z3_QUANTIFIER_AST )
            return Z3_is_lambda( _ctx, ast( h ) ) ? 1 : 0;

        if ( Z3_get_ast_kind( _ctx, ast( h ) ) != Z3_APP_AST )
            return 0;

        return Z3_get_app_num_args( _ctx, Z3_to_app( _ctx, ast( h ) ) );
    }

    ExprHandle child( ExprHandle h, u32 index ) const override
    {
        ASSERT( index < child_count( h ) );

        if ( Z3_get_ast_kind( _ctx, ast( h ) ) == Z3_QUANTIFIER_AST )
            return own( Z3_get_quantifier_body( _ctx, ast( h ) ) );

        return own( Z3_get_app_arg( _ctx, Z3_to_app( _ctx, ast( h ) ), index ) );
    }
    u32 param( ExprHandle h, u32 index ) const override
    {
        ASSERT( Z3_get_ast_kind( _ctx, ast( h ) ) == Z3_APP_AST );

        Z3_func_decl decl = Z3_get_app_decl( _ctx, Z3_to_app( _ctx, ast( h ) ) );
        ASSERT( index < Z3_get_decl_num_parameters( _ctx, decl ) );
        ASSERT( Z3_get_decl_parameter_kind( _ctx, decl, index ) == Z3_PARAMETER_INT );

        return Z3_get_decl_int_parameter( _ctx, decl, index );
    }

    opt< u64 > numeral_u64( ExprHandle h ) const override
    {
        if ( op( h ) != Expr::Op::Numeral || Z3_get_sort_kind(
                _ctx, Z3_get_sort( _ctx, ast( h ) ) ) != Z3_BV_SORT )
            return {};

        u64 out = 0;
        if ( !Z3_get_numeral_uint64( _ctx, ast( h ), &out ) )
            return {};

        return out;
    }

    std::string numeral_string( ExprHandle h ) const override
    {
        ASSERT( op( h ) == Expr::Op::Numeral );
        ASSERT( Z3_get_sort_kind( _ctx, Z3_get_sort( _ctx, ast( h ) ) ) == Z3_BV_SORT );

        return Z3_get_numeral_string( _ctx, ast( h ) );
    }

    bool identical( ExprHandle a, ExprHandle b ) const override
    {
        return Z3_is_eq_ast( _ctx, ast( a ), ast( b ) );
    }

    u64 hash( ExprHandle h ) const override
    {
        return Z3_get_ast_hash( _ctx, ast( h ) );
    }

    std::string display( ExprHandle h ) const override
    {
        return Z3_ast_to_string( _ctx, ast( h ) );
    }

    ExprHandle simplify( ExprHandle h, unsigned max_steps ) override
    {
        if ( max_steps == 0 )
        {
            try
            {
                return own( _simplify_cache.rewrite( ast( h ) ) );
            }
            catch ( const z3::exception &error )
            {
                throw BackendFailure( error.what() );
            }
        }

        Z3_params params = Z3_mk_params( _ctx );
        Z3_params_inc_ref( _ctx, params );

        try
        {
            auto symbol = Z3_mk_string_symbol( _ctx, "max_steps" );
            Z3_params_set_uint( _ctx, params, symbol, max_steps );

            ExprHandle result = own( Z3_simplify_ex( _ctx, ast( h ), params ) );

            Z3_params_dec_ref( _ctx, params );
            return result;
        }
        catch ( ... )
        {
            Z3_params_dec_ref( _ctx, params ); throw;
        }
    }

    ptr< backend::Solver > solver() override
    {
        return make_ptr< Z3_Solver >( _context );
    }

private:

    z3::context _context;
    Z3_context _ctx = _context;
    Z3ArrayReader _array_reader{ _context };
    Z3SimplifyCache _simplify_cache{ _context };


    ExprHandle own( Z3_ast a ) const
    {
        if ( Z3_get_error_code( _ctx ) != Z3_OK )
        {
            auto code = Z3_get_error_code( _ctx );
            throw BackendFailure( Z3_get_error_msg( _ctx, code ) );
        }

        ASSERT( a != nullptr, "z3 returned a null ast without an error" );

        Z3_inc_ref( _ctx, a );
        return handle( a );
    }

    Z3_sort native_sort( Expr::Sort sort ) const
    {
        switch ( sort.kind() )
        {
            case Expr::Kind::Bool:
                return Z3_mk_bool_sort( _ctx );
            case Expr::Kind::BV:
                return Z3_mk_bv_sort( _ctx, sort.width() );
            case Expr::Kind::Float:
            {
                auto exp_bits = sort.exponent_width();
                auto sig_bits = sort.significand_width();

                return Z3_mk_fpa_sort( _ctx, exp_bits, sig_bits );
            }
            case Expr::Kind::RoundingMode:
                return Z3_mk_fpa_rounding_mode_sort( _ctx );
            case Expr::Kind::Array:
            {
                auto domain = Z3_mk_bv_sort( _ctx, sort.index_width() );
                auto range = sort.elem_kind() == Expr::Kind::Bool
                    ? Z3_mk_bool_sort( _ctx )
                    : Z3_mk_bv_sort( _ctx, sort.elem_width() );

                return Z3_mk_array_sort( _ctx, domain, range );
            }
        }

        UNREACHABLE();
    }

    Z3_ast make_ast( Expr::Op op, view< ExprHandle > args, u32 p0, u32 p1 )
    {
        const auto a = [ & ]( u64 i ) -> Z3_ast
        {
            ASSERT( i < args.size(), "missing operation operand" );
            return ast( args[ i ] );
        };

        const auto arity = [ & ]( u64 n )
        {
            ASSERT( args.size() == n, "operation arity mismatch" );
        };

        const auto binary = [ & ]( auto func )
        {
            arity( 2 );
            return func( _ctx, a( 0 ), a( 1 ) );
        };

        const auto rounded_binary = [ & ]( auto func )
        {
            ASSERT( args.size() == 2 || args.size() == 3,
                "FP operation arity mismatch" );

            const z3::expr rm( _context,
                args.size() == 3 ? a( 0 ) : Z3_mk_fpa_rne( _ctx ) );

            return func( _ctx, rm, a( args.size() - 2 ), a( args.size() - 1 ) );
        };

        switch ( op )
        {
            case Expr::Op::Not:
            {
                arity( 1 );
                return Z3_mk_not( _ctx, a( 0 ) );
            }
            case Expr::Op::And:
            case Expr::Op::Or:
            {
                ASSERT( args.size() >= 2 );

                std::vector< Z3_ast > data;
                data.resize( args.size() );

                for ( u64 i = 0; i < args.size(); ++i )
                    data[ i ] = ast( args[ i ] );

                if ( op == Expr::Op::And )
                    return Z3_mk_and( _ctx, args.size(), data.data() );
                else
                    return Z3_mk_or( _ctx, args.size(), data.data() );
            }
            case Expr::Op::Xor:     return binary( Z3_mk_xor );
            case Expr::Op::Implies: return binary( Z3_mk_implies );
            case Expr::Op::Eq:      return binary( Z3_mk_eq );
            case Expr::Op::Distinct:
            {
                ASSERT( args.size() >= 2 );

                std::vector< Z3_ast > data;
                data.resize( args.size() );

                for ( u64 i = 0; i < args.size(); ++i )
                    data[ i ] = ast( args[ i ] );

                return Z3_mk_distinct( _ctx, args.size(), data.data() );
            }
            case Expr::Op::Ite:
            {
                arity( 3 );
                return Z3_mk_ite( _ctx, a( 0 ), a( 1 ), a( 2 ) );
            }
            case Expr::Op::Add:     return binary( Z3_mk_bvadd );
            case Expr::Op::Sub:     return binary( Z3_mk_bvsub );
            case Expr::Op::Mul:     return binary( Z3_mk_bvmul );
            case Expr::Op::UDiv:    return binary( Z3_mk_bvudiv );
            case Expr::Op::SDiv:    return binary( Z3_mk_bvsdiv );
            case Expr::Op::URem:    return binary( Z3_mk_bvurem );
            case Expr::Op::SRem:    return binary( Z3_mk_bvsrem );
            case Expr::Op::BVAnd:   return binary( Z3_mk_bvand );
            case Expr::Op::BVOr:    return binary( Z3_mk_bvor );
            case Expr::Op::BVXor:   return binary( Z3_mk_bvxor );
            case Expr::Op::Shl:     return binary( Z3_mk_bvshl );
            case Expr::Op::LShr:    return binary( Z3_mk_bvlshr );
            case Expr::Op::AShr:    return binary( Z3_mk_bvashr );
            case Expr::Op::Ult:     return binary( Z3_mk_bvult );
            case Expr::Op::Ule:     return binary( Z3_mk_bvule );
            case Expr::Op::Ugt:     return binary( Z3_mk_bvugt );
            case Expr::Op::Uge:     return binary( Z3_mk_bvuge );
            case Expr::Op::Slt:     return binary( Z3_mk_bvslt );
            case Expr::Op::Sle:     return binary( Z3_mk_bvsle );
            case Expr::Op::Sgt:     return binary( Z3_mk_bvsgt );
            case Expr::Op::Sge:     return binary( Z3_mk_bvsge );
            case Expr::Op::Concat:  return binary( Z3_mk_concat );
            case Expr::Op::Select:  return binary( Z3_mk_select );
            case Expr::Op::Neg:
            {
                arity( 1 );
                return Z3_mk_bvneg( _ctx, a( 0 ) );
            }
            case Expr::Op::BVNot:
            {
                arity( 1 );
                return Z3_mk_bvnot( _ctx, a( 0 ) );
            }
            case Expr::Op::Extract:
            {
                arity( 1 );
                return Z3_mk_extract( _ctx, p0, p1, a( 0 ) );
            }
            case Expr::Op::ZExt:
            {
                arity( 1 );
                return Z3_mk_zero_ext( _ctx, p0, a( 0 ) );
            }
            case Expr::Op::SExt:
            {
                arity( 1 );
                return Z3_mk_sign_ext( _ctx, p0, a( 0 ) );
            }
            case Expr::Op::Store:
            {
                arity( 3 );
                return Z3_mk_store( _ctx, a( 0 ), a( 1 ), a( 2 ) );
            }

            case Expr::Op::FpAdd:   return rounded_binary( Z3_mk_fpa_add );
            case Expr::Op::FpSub:   return rounded_binary( Z3_mk_fpa_sub );
            case Expr::Op::FpMul:   return rounded_binary( Z3_mk_fpa_mul );
            case Expr::Op::FpDiv:   return rounded_binary( Z3_mk_fpa_div );
            case Expr::Op::FpEq:    return binary( Z3_mk_fpa_eq );
            case Expr::Op::FpLt:    return binary( Z3_mk_fpa_lt );
            case Expr::Op::FpLe:    return binary( Z3_mk_fpa_leq );
            case Expr::Op::FpGt:    return binary( Z3_mk_fpa_gt );
            case Expr::Op::FpGe:    return binary( Z3_mk_fpa_geq );
            case Expr::Op::FpIsNaN:
            {
                arity( 1 );
                return Z3_mk_fpa_is_nan( _ctx, a( 0 ) );
            }
            case Expr::Op::FpToBits:
            {
                arity( 1 );
                return Z3_mk_fpa_to_ieee_bv( _ctx, a( 0 ) );
            }
            case Expr::Op::FpFromBits:
            {
                arity( 1 );
                const z3::sort target( _context, Z3_mk_fpa_sort( _ctx, p0, p1 ) );
                return Z3_mk_fpa_to_fp_bv( _ctx, a( 0 ), target );
            }
            case Expr::Op::FpToFp:
            case Expr::Op::FpFromSBV:
            case Expr::Op::FpFromUBV:
            {
                ASSERT( args.size() == 1 || args.size() == 2,
                    "FP conversion arity mismatch" );

                const z3::sort target( _context, Z3_mk_fpa_sort( _ctx, p0, p1 ) );
                const z3::expr rm( _context, args.size() == 2
                    ? a( 0 ) : Z3_mk_fpa_rne( _ctx ) );
                const auto term = a( args.size() - 1 );

                if ( op == Expr::Op::FpToFp )
                    return Z3_mk_fpa_to_fp_float( _ctx, rm, term, target );

                if ( op == Expr::Op::FpFromSBV )
                    return Z3_mk_fpa_to_fp_signed( _ctx, rm, term, target );

                return Z3_mk_fpa_to_fp_unsigned( _ctx, rm, term, target );
            }
            case Expr::Op::FpRound:
            case Expr::Op::FpToSBV:
            case Expr::Op::FpToUBV:
            {
                ASSERT( args.size() == 1 || args.size() == 2,
                    "FP integral arity mismatch" );

                const z3::expr rm( _context,
                    args.size() == 2 ? a( 0 ) : Z3_mk_fpa_rtz( _ctx ) );
                const auto term = a( args.size() - 1 );

                if ( op == Expr::Op::FpRound )
                    return Z3_mk_fpa_round_to_integral( _ctx, rm, term );

                ASSERT( p0 != 0, "FP integer width must be nonzero" );

                if ( op == Expr::Op::FpToSBV )
                    return Z3_mk_fpa_to_sbv( _ctx, rm, term, p0 );

                return Z3_mk_fpa_to_ubv( _ctx, rm, term, p0 );
            }

            default: throw Unsupported( "operation has no Z3 scalar builder" );
        }

        UNREACHABLE();
    }
};


ptr< backend::Provider > make_z3()
{
    return make_ptr< Z3_Backend >();
}

} // namespace sala::sym::smt
