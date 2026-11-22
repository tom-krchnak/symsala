#pragma once

#include "core/types.hpp"

namespace sala::sym::expr
{

enum class Op : u8
{
    Unknown,

    Symbol,

    True,
    False,

    Numeral,

    Not,
    And,
    Or,
    Xor,
    Implies,
    Eq,
    Distinct,
    Ite,

    Add,
    Sub,
    Mul,
    UDiv,
    SDiv,
    URem,
    SRem,

    Neg,
    BVAnd,
    BVOr,
    BVXor,
    BVNot,

    Shl,
    LShr,
    AShr,

    Ult,
    Ule,
    Ugt,
    Uge,
    Slt,
    Sle,
    Sgt,
    Sge,

    Extract,
    ZExt,
    SExt,
    Concat,

    Select,
    Store,

    ConstArray,

    FpAdd,
    FpSub,
    FpMul,
    FpDiv,
    FpEq,
    FpLt,
    FpLe,
    FpGt,
    FpGe,

    FpIsNaN,
    FpFromBits,
    FpToBits,
    FpToFp,

    FpRound,

    FpToSBV,
    FpToUBV,
    FpFromSBV,
    FpFromUBV,
};

} // namespace sala::sym::expr
