#pragma once

#include <optional>
#include <string_view>

namespace types {
    enum class NumericType {
        Int32,
        Int64,
        Uint32,
        Uint64,
        Float,
        Double
    };

    inline bool Floating(NumericType type) {
        return type == NumericType::Float || type == NumericType::Double;
    }

    inline bool CanAssign(NumericType target, NumericType source) {
        return Floating(target) == Floating(source);
    }

    inline std::string_view Name(NumericType type) {
        switch (type) {
            case NumericType::Int32:
                return "int32";
            case NumericType::Int64:
                return "int64";
            case NumericType::Uint32:
                return "uint32";
            case NumericType::Uint64:
                return "uint64";
            case NumericType::Float:
                return "float";
            case NumericType::Double:
                return "double";
        }
        __builtin_unreachable();
    }

    inline bool Unsigned(NumericType type) {
        return type == NumericType::Uint32 || type == NumericType::Uint64;
    }

    inline unsigned Width(NumericType type) {
        return type == NumericType::Int32 || type == NumericType::Uint32 || type == NumericType::Float ? 32 : 64;
    }

    inline NumericType CommonType(NumericType left, NumericType right) {
        if (left == NumericType::Double || right == NumericType::Double)
            return NumericType::Double;
        if (left == NumericType::Float || right == NumericType::Float)
            return NumericType::Float;
        if (Width(left) != Width(right))
            return Width(left) > Width(right) ? left : right;
        if (Unsigned(left))
            return left;
        return right;
    }

    inline std::optional<NumericType> ResolveNumericType(std::string_view name) {
        if (name == "i32")
            return NumericType::Int32;
        if (name == "i64")
            return NumericType::Int64;
        if (name == "u32")
            return NumericType::Uint32;
        if (name == "u64")
            return NumericType::Uint64;
        if (name == "float")
            return NumericType::Float;
        if (name == "double")
            return NumericType::Double;
        return std::nullopt;
    }
}  // namespace types
