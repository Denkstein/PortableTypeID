// portable_type_id.hpp
//
// Compile-time type IDs built with C++26 static reflection (P2996).
//
//   static_assert(portable_id::type_id<int>() != portable_id::type_id<long>());
//   constexpr auto id   = portable_id::type_id_v<std::vector<int>>;
//   constexpr auto name = portable_id::type_name_v<std::vector<int>>;
//       // "std::vector<int,std::allocator<int>>"
//
// Option: fixed-width integer names
//   By default every alias is resolved to the built-in type it stands for, so
//   std::int64_t is named "long" on Linux and "long long" on Windows and macOS,
//   and its ID differs between those platforms. With the fixed_width option,
//   each built-in integer type is named after the <cstdint> alias that denotes
//   it on the target platform instead:
//
//     portable_id::type_name_v<std::int64_t, portable_id::fixed_width>
//         // "std::int64_t" on every platform
//     portable_id::type_id<std::vector<std::int64_t>, portable_id::fixed_width>()
//         // the same ID on every platform
//
//   Distinct types keep distinct names: each alias denotes exactly one type,
//   and integer types that no alias denotes keep their own spelling (on Linux,
//   long becomes "std::int64_t" but long long stays "long long"). The price is
//   that plain int/long/long long become platform-dependent instead: on
//   bare-metal ARM, std::int32_t is long, so int keeps the name "int" there.
//   Use the option when you spell integer types with the fixed-width aliases.
//
// Why not just hash std::meta::display_string_of(^^T)?
//   display_string_of() is implementation-defined. GCC and Clang spell types
//   differently ("unsigned" vs "unsigned int", spacing, inline namespaces,
//   default template arguments, ...). This header never uses it. Instead it
//   builds its own canonical name from primitives whose results the standard
//   specifies (identifiers, scopes, template arguments, type traits), then
//   hashes that name with 64-bit FNV-1a. Same type => same bytes => same ID on
//   every conforming compiler.
//
// The canonical name:
//   * uses fully qualified names (no leading "::"), with every alias removed
//     (std::size_t -> unsigned long, std::string -> std::basic_string<...>);
//   * writes type operators as suffixes, applied left to right:
//       int const*         pointer to const int
//       int* const         const pointer to int
//       int[3]*            pointer to array of 3 int
//       int(char,...)*     pointer to variadic function
//       void(int) const A::*   pointer to const member function of A
//     Function cv/ref qualifiers carry a leading space (" &", " &&") so that a
//     ref-qualified function type is never confused with a reference to a
//     function ("void(int)&").
//   * writes class-type template arguments as "(type){part,part,...}", listing
//     base classes, then data members, in declaration order, with arrays as
//     "{element,...}" and empty subobjects left out, e.g.
//     Tag<(Point){(int)1,(int)2}>;
//   * writes constant template arguments as "(type)value", e.g.
//     std::array<int,(unsigned long)4> (or, with the fixed_width option on
//     Linux, std::array<std::int32_t,(std::uint64_t)4>);
//   * drops the standard library's internal ABI namespaces (std::__1,
//     std::__cxx11, ...), so libc++, libstdc++ and MSVC STL agree on names
//     like std::basic_string<...>.
//
// Limits (each one is a compile-time error, never a silently wrong ID):
//   * types with no name: lambdas/closures, unnamed structs and enums;
//   * types declared inside a function (local classes);
//   * constant template arguments that are not integers, enums, bool,
//     characters, nullptr, float/double, functions/function pointers, or
//     classes and arrays built from these (e.g. pointers or references to
//     objects, pointers to members, unions, classes with reference members).
//
// Class-type arguments of standard library types (std::array, std::pair, ...)
// are encoded from the library's private data members, so their IDs match
// across compilers that use the same standard library, but may differ between
// libstdc++, libc++ and the MSVC STL if those lay the type out differently.
//
// Requires a compiler that implements <meta> as specified in the C++26 draft,
// e.g. GCC 16+ with -std=c++26 -freflection. This version uses only the
// draft API. The Bloomberg clang-p2996 fork (trunk of November 2026) needs two
// workarounds: it has no meta::is_vararg_function, and it does not reflect a
// function-pointer template argument as a value.

#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif

namespace portable_id
{

using id_type = std::uint64_t;

// Naming options. They are passed as a template argument (type_id<T, Opt>), so
// code using different options can coexist in one program without ODR issues.
// Only compare IDs that were made with the same options.
struct options
{
    // Name each built-in integer type after the <cstdint> fixed-width alias that
    // denotes it on the target platform: std::int8_t ... std::int64_t and
    // std::uint8_t ... std::uint64_t. Integer types that no such alias denotes
    // keep their own spelling.
    bool fixed_width_integers = false;
};

// Preset for options{.fixed_width_integers = true}.
inline constexpr options fixed_width{.fixed_width_integers = true};

namespace detail
{

// Short alias for the reflection namespace (an alias, not a using-directive).
namespace meta = std::meta;

// ---------------------------------------------------------------------------
// Error reporting. Calling a non-constexpr function stops constant
// evaluation, and every compiler reports the call (including the message
// argument) in the diagnostic.
// ---------------------------------------------------------------------------
inline void unsupported(const char* /*reason*/)
{}

// ---------------------------------------------------------------------------
// Hash: 64-bit FNV-1a over the bytes of the canonical name.
// ---------------------------------------------------------------------------
constexpr id_type fnv1a64(std::string_view s)
{
    id_type h = 0xcbf29ce484222325ull;
    for (unsigned char c : s)
    {
        h ^= c;
        h *= 0x100000001b3ull;
    }
    return h;
}

// ---------------------------------------------------------------------------
// Helpers that are instantiated through std::meta::substitute() to read
// information the reflection API does not expose directly.
// ---------------------------------------------------------------------------

// Pointer-to-member decomposition (there is no std::meta query for the class).
template <class>
struct member_pointer_parts;

template <class M, class C>
struct member_pointer_parts<M C::*>
{
    static constexpr meta::info member = ^^M;
    static constexpr meta::info cls = ^^C;
};
template <class T>
inline constexpr meta::info member_pointer_member = member_pointer_parts<T>::member;
template <class T>
inline constexpr meta::info member_pointer_class = member_pointer_parts<T>::cls;

// Integer / enum constant -> sign + 64-bit magnitude (avoids picking a type
// for meta::extract<> during constant evaluation of the consteval interpreter).
template <auto V>
consteval auto nttp_as_integer()
{
    if constexpr (std::is_enum_v<decltype(V)>)
    {
        return std::to_underlying(V);
    }
    else
    {
        return V;
    }
}

template <auto V>
inline constexpr bool nttp_negative = [] {
    constexpr auto v = nttp_as_integer<V>();
    if constexpr (std::is_signed_v<std::remove_cv_t<decltype(v)>>)
    {
        return v < 0;
    }
    else
    {
        return false;
    }
}();
template <auto V>
inline constexpr std::uint64_t nttp_magnitude = [] {
    constexpr auto v = nttp_as_integer<V>();
    if constexpr (std::is_signed_v<std::remove_cv_t<decltype(v)>>)
    {
        // Modular arithmetic: correct even for the most negative value.
        return v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
    }
    else
    {
        return static_cast<std::uint64_t>(v);
    }
}();

// float / double constant -> its IEEE-754 bit pattern.
template <auto V>
inline constexpr std::uint64_t nttp_float_bits = [] {
    using F = std::remove_cv_t<decltype(V)>;
    if constexpr (sizeof(F) == 4)
    {
        return std::uint64_t{std::bit_cast<std::uint32_t>(V)};
    }
    else
    {
        return std::bit_cast<std::uint64_t>(V);
    }
}();

// Function pointer constant -> reflection of the function it points to.
template <auto V>
inline constexpr meta::info nttp_function_target = meta::reflect_function(*V);

// Parts of a constant object of class or array type (a template parameter
// object or one of its subobjects). M is a non-static data member or a base
// class of Obj's type; I is an array index.
//   *_constant: the part as a constant (a value for scalars, a template
//               parameter object for classes), via meta::reflect_constant.
//   *_array:    a part of array type, as an object (arrays cannot be passed
//               to reflect_constant).
template <auto& Obj, meta::info M>
inline constexpr meta::info nttp_subobject_constant = meta::reflect_constant(Obj.[:M:]);
template <auto& Obj, meta::info M>
inline constexpr meta::info nttp_subobject_array = meta::reflect_object(Obj.[:M:]);
template <auto& Arr, std::size_t I>
inline constexpr meta::info nttp_element_constant = meta::reflect_constant(Arr[I]);
template <auto& Arr, std::size_t I>
inline constexpr meta::info nttp_element_array = meta::reflect_object(Arr[I]);

// Aliases of our own for types that the standard library may declare with a
// using-declaration rather than an alias (^^ cannot reflect a using-declaration).
using nullptr_alias = decltype(nullptr);
using info_alias = decltype(^^int);
#if defined(__STDCPP_FLOAT16_T__)
using float16_alias = std::float16_t;
#endif
#if defined(__STDCPP_FLOAT32_T__)
using float32_alias = std::float32_t;
#endif
#if defined(__STDCPP_FLOAT64_T__)
using float64_alias = std::float64_t;
#endif
#if defined(__STDCPP_FLOAT128_T__)
using float128_alias = std::float128_t;
#endif
#if defined(__STDCPP_BFLOAT16_T__)
using bfloat16_alias = std::bfloat16_t;
#endif

#if defined(__SIZEOF_INT128__)
__extension__ typedef __int128 int128_alias;
__extension__ typedef unsigned __int128 uint128_alias;
#endif

// ---------------------------------------------------------------------------
// Small string helpers.
// ---------------------------------------------------------------------------

// Identifiers are taken as UTF-8 (meta::u8identifier_of) so the bytes do not
// depend on the compiler's ordinary literal encoding.
consteval void append_utf8(std::string& out, std::u8string_view s)
{
    for (char8_t c : s)
    {
        out += static_cast<char>(c);
    }
}

constexpr void append_unsigned(std::string& out, std::uint64_t v, unsigned base)
{
    char buf[64];
    int n = 0;
    do
    {
        buf[n++] = "0123456789abcdef"[v % base];
        v /= base;
    } while (v != 0);
    while (n > 0)
    {
        out += buf[--n];
    }
}

consteval bool is_reserved_identifier(std::u8string_view id)
{
    return id.size() >= 2 && id[0] == u8'_' && (id[1] == u8'_' || (id[1] >= u8'A' && id[1] <= u8'Z'));
}

consteval bool is_within_std(meta::info scope)
{
    for (meta::info s = scope; s != ^^::; s = meta::parent_of(s))
    {
        if (s == ^^std)
        {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// The canonical name builder.
// ---------------------------------------------------------------------------
struct name_builder
{
    std::string out;
    options opt;
};

consteval void append_type(name_builder& b, meta::info t);
consteval void append_value(name_builder& b, meta::info value);
consteval void append_scope(name_builder& b, meta::info scope);
consteval void append_qualified(name_builder& b, meta::info entity);

consteval void append_identifier(name_builder& b, meta::info e)
{
    if (!meta::has_identifier(e) || meta::u8identifier_of(e).empty())
    {
        unsupported("unnamed entity (lambda/closure, unnamed class or enum, "
                    "or operator function) has no portable name");
        return;
    }
    append_utf8(b.out, meta::u8identifier_of(e));
}

// "ns::Outer<int>::" etc. Prints nothing for the global namespace.
consteval void append_scope(name_builder& b, meta::info scope)
{
    if (scope == ^^::)
    {
        return;
    }

    if (meta::is_namespace(scope))
    {
        meta::info parent = meta::parent_of(scope);
        append_scope(b, parent);
        if (!meta::has_identifier(scope) || meta::u8identifier_of(scope).empty())
        {
            b.out += "(anonymous namespace)::";
            return;
        }
        std::u8string_view id = meta::u8identifier_of(scope);
        // Standard library ABI/implementation namespaces: std::__1 (libc++),
        // std::__cxx11 (libstdc++), std::__fs, ... Only the implementation may
        // use reserved names, so skipping them inside std is safe and makes the
        // name independent of which standard library is in use.
        if (is_reserved_identifier(id) && is_within_std(parent))
        {
            return;
        }
        append_utf8(b.out, id);
        b.out += "::";
        return;
    }

    if (meta::is_type(scope))
    {
        append_type(b, scope);
        b.out += "::";
        return;
    }

    unsupported("types declared inside a function (local classes) have no portable name");
}

consteval bool is_function_pointer_type(meta::info t)
{
    t = meta::remove_cv(meta::dealias(t));
    return meta::is_pointer_type(t) && meta::is_function_type(meta::remove_pointer(t));
}

consteval void append_function(name_builder& b, meta::info fn)
{
    append_qualified(b, fn);
    b.out += "{";
    append_type(b, meta::type_of(fn)); // disambiguates overloads
    b.out += "}";
}

consteval void append_constant(name_builder& b, meta::info value)
{
    meta::info t = meta::remove_cv(meta::dealias(meta::type_of(value)));

    if (t == meta::dealias(^^nullptr_alias))
    {
        b.out += "nullptr";
        return;
    }

    if (meta::is_integral_type(t) || meta::is_enum_type(t))
    {
        if (meta::size_of(t) > 8)
        {
            unsupported("integer template arguments wider than 64 bits are not supported");
            return;
        }
        b.out += "(";
        append_type(b, t);
        b.out += ")";
        if (meta::extract<bool>(meta::substitute(^^nttp_negative, {
                                                                      value})))
        {
            b.out += "-";
        }
        append_unsigned(b.out,
                        meta::extract<std::uint64_t>(meta::substitute(^^nttp_magnitude,
                                                                      {
                                                                          value})),
                        10);
        return;
    }

    if (t == ^^float || t == ^^double)
    {
        b.out += "(";
        append_type(b, t);
        b.out += ")0x";
        append_unsigned(b.out,
                        meta::extract<std::uint64_t>(meta::substitute(^^nttp_float_bits,
                                                                      {
                                                                          value})),
                        16);
        return;
    }

    if (is_function_pointer_type(t))
    {
        b.out += "&";
        append_function(b, meta::extract<meta::info>(meta::substitute(^^nttp_function_target, {
                                                                                                  value})));
        return;
    }

    unsupported("this kind of constant template argument has no portable encoding "
                "(supported: integers, enums, bool, characters, nullptr, float, "
                "double, functions, function pointers, and classes and arrays of these)");
}

// Value of a class-type constant: "{part,part,...}" with the base classes first
// and then the non-static data members, each in declaration order. The type is
// written by the caller (or is implied by the enclosing member), so values only
// need to be distinguished within one type. Subobjects of empty class type are
// skipped: they hold no value, and skipping them keeps e.g. std::pair (which has
// an empty base class in libstdc++ but not in libc++) the same across libraries.
consteval void append_class_value(name_builder& b, meta::info obj)
{
    meta::info t = meta::remove_cv(meta::dealias(meta::type_of(obj)));
    b.out += "{";
    bool first = true;

    for (meta::info base : meta::bases_of(t, meta::access_context::unchecked()))
    {
        if (meta::is_empty_type(meta::type_of(base)))
        {
            continue;
        }
        if (!first)
        {
            b.out += ",";
        }
        first = false;
        append_value(b, meta::extract<meta::info>(
                            meta::substitute(^^nttp_subobject_constant, {
                                                                            obj, meta::reflect_constant(base)})));
    }

    for (meta::info m : meta::nonstatic_data_members_of(t, meta::access_context::unchecked()))
    {
        meta::info mt = meta::dealias(meta::type_of(m));
        if (meta::is_reference_type(mt))
        {
            unsupported("class-type template arguments with reference members are not "
                        "supported (references to objects have no portable encoding)");
            return;
        }
        if (meta::is_empty_type(mt))
        {
            continue;
        }
        if (!first)
        {
            b.out += ",";
        }
        first = false;
        meta::info helper = meta::is_array_type(mt) ? ^^nttp_subobject_array : ^^nttp_subobject_constant;
        append_value(b, meta::extract<meta::info>(meta::substitute(helper, {obj, meta::reflect_constant(m)})));
    }

    b.out += "}";
}

// Value of an array-type constant: "{element,element,...}".
consteval void append_array_value(name_builder& b, meta::info arr)
{
    meta::info t = meta::remove_cv(meta::dealias(meta::type_of(arr)));
    meta::info element = meta::dealias(meta::remove_extent(t));
    meta::info helper = meta::is_array_type(element) ? ^^nttp_element_array : ^^nttp_element_constant;
    b.out += "{";
    for (std::size_t i = 0, n = meta::extent(t); i < n; ++i)
    {
        if (i != 0)
        {
            b.out += ",";
        }
        append_value(b, meta::extract<meta::info>(meta::substitute(helper, {arr, meta::reflect_constant(i)})));
    }
    b.out += "}";
}

// Any constant that can appear inside a class-type template argument.
consteval void append_value(name_builder& b, meta::info value)
{
    meta::info t = meta::remove_cv(meta::dealias(meta::type_of(value)));
    if (meta::is_class_type(t))
    {
        append_class_value(b, value);
    }
    else if (meta::is_union_type(t))
    {
        unsupported("union-type template arguments are not supported");
    }
    else if (meta::is_array_type(t))
    {
        append_array_value(b, value);
    }
    else
    {
        append_constant(b, value);
    }
}

// A template parameter object is the unique object for its value, so
// constant_of() (which yields the template parameter object with the same
// value as its argument) returns it unchanged. Any other object of class type,
// such as one bound to a reference template parameter, maps to a different
// object.
consteval bool is_template_parameter_object(meta::info obj)
{
    return meta::constant_of(obj) == obj;
}

consteval void append_template_args(name_builder& b, meta::info specialization)
{
    b.out += "<";
    bool first = true;
    for (meta::info arg : meta::template_arguments_of(specialization))
    {
        if (!first)
        {
            b.out += ",";
        }
        first = false;

        if (meta::is_type(arg))
        {
            append_type(b, arg);
        }
        else if (meta::is_template(arg))
        {
            append_qualified(b, arg); // template template argument
        }
        else if (meta::is_function(arg))
        {
            append_function(b, arg); // reference-to-function parameter
        }
        else if (meta::is_value(arg))
        {
            append_constant(b, arg);
        }
        else if (meta::is_object(arg) && meta::is_class_type(meta::remove_cv(meta::type_of(arg))) &&
                 is_template_parameter_object(arg))
        {
            // Class-type argument, reflected as its template parameter object:
            // "(Type){part,part,...}". The type is needed because the parameter
            // may be declared auto.
            b.out += "(";
            append_type(b, meta::remove_cv(meta::type_of(arg)));
            b.out += ")";
            append_class_value(b, arg);
        }
        else
        {
            unsupported("this kind of constant template argument has no portable encoding "
                        "(references to objects and union-type arguments are not supported)");
        }
    }
    b.out += ">";
}

// Fully qualified name of a class, enum, union, template, or function,
// including template arguments when it is a specialization.
consteval void append_qualified(name_builder& b, meta::info e)
{
    append_scope(b, meta::parent_of(e));
    if (meta::has_template_arguments(e))
    {
        append_identifier(b, meta::template_of(e));
        append_template_args(b, e);
    }
    else
    {
        append_identifier(b, e);
    }
}

// libstdc++'s <cstdint> brings the fixed-width names into std with
// using-declarations (`using ::int8_t;`), and ^^ cannot be applied to a
// using-declaration. Reflect aliases of our own instead: they are real type
// aliases on every standard library, and meta::dealias sees through them.
#if defined(INT8_MAX)
using int8_alias = std::int8_t;
#endif
#if defined(INT16_MAX)
using int16_alias = std::int16_t;
#endif
#if defined(INT32_MAX)
using int32_alias = std::int32_t;
#endif
#if defined(INT64_MAX)
using int64_alias = std::int64_t;
#endif
#if defined(UINT8_MAX)
using uint8_alias = std::uint8_t;
#endif
#if defined(UINT16_MAX)
using uint16_alias = std::uint16_t;
#endif
#if defined(UINT32_MAX)
using uint32_alias = std::uint32_t;
#endif
#if defined(UINT64_MAX)
using uint64_alias = std::uint64_t;
#endif

consteval std::string_view fixed_width_name(meta::info t)
{
    // Each alias exists only if the platform has an integer type of exactly
    // that width; <cstdint> defines the matching *_MAX macro if and only if so.
#if defined(INT8_MAX)
    if (t == meta::dealias(^^int8_alias))
    {
        return "std::int8_t";
    }
#endif
#if defined(INT16_MAX)
    if (t == meta::dealias(^^int16_alias))
    {
        return "std::int16_t";
    }
#endif
#if defined(INT32_MAX)
    if (t == meta::dealias(^^int32_alias))
    {
        return "std::int32_t";
    }
#endif
#if defined(INT64_MAX)
    if (t == meta::dealias(^^int64_alias))
    {
        return "std::int64_t";
    }
#endif
#if defined(UINT8_MAX)
    if (t == meta::dealias(^^uint8_alias))
    {
        return "std::uint8_t";
    }
#endif
#if defined(UINT16_MAX)
    if (t == meta::dealias(^^uint16_alias))
    {
        return "std::uint16_t";
    }
#endif
#if defined(UINT32_MAX)
    if (t == meta::dealias(^^uint32_alias))
    {
        return "std::uint32_t";
    }
#endif
#if defined(UINT64_MAX)
    if (t == meta::dealias(^^uint64_alias))
    {
        return "std::uint64_t";
    }
#endif
    return {};
}

consteval std::string_view fundamental_name(meta::info t, options opt)
{
    if (opt.fixed_width_integers)
    {
        std::string_view name = fixed_width_name(t);
        if (!name.empty())
        {
            return name;
        }
    }
    if (t == ^^void)
    {
        return "void";
    }
    if (t == meta::dealias(^^nullptr_alias))
    {
        return "std::nullptr_t";
    }
    if (t == meta::dealias(^^info_alias))
    {
        return "std::meta::info";
    }
    if (t == ^^bool)
    {
        return "bool";
    }
    if (t == ^^char)
    {
        return "char";
    }
    if (t == ^^signed char)
    {
        return "signed char";
    }
    if (t == ^^unsigned char)
    {
        return "unsigned char";
    }
    if (t == ^^wchar_t)
    {
        return "wchar_t";
    }
    if (t == ^^char8_t)
    {
        return "char8_t";
    }
    if (t == ^^char16_t)
    {
        return "char16_t";
    }
    if (t == ^^char32_t)
    {
        return "char32_t";
    }
    if (t == ^^short)
    {
        return "short";
    }
    if (t == ^^unsigned short)
    {
        return "unsigned short";
    }
    if (t == ^^int)
    {
        return "int";
    }
    if (t == ^^unsigned int)
    {
        return "unsigned int";
    }
    if (t == ^^long)
    {
        return "long";
    }
    if (t == ^^unsigned long)
    {
        return "unsigned long";
    }
    if (t == ^^long long)
    {
        return "long long";
    }
    if (t == ^^unsigned long long)
    {
        return "unsigned long long";
    }
    if (t == ^^float)
    {
        return "float";
    }
    if (t == ^^double)
    {
        return "double";
    }
    if (t == ^^long double)
    {
        return "long double";
    }
#if defined(__STDCPP_FLOAT16_T__)
    if (t == meta::dealias(^^float16_alias))
    {
        return "std::float16_t";
    }
#endif
#if defined(__STDCPP_FLOAT32_T__)
    if (t == meta::dealias(^^float32_alias))
    {
        return "std::float32_t";
    }
#endif
#if defined(__STDCPP_FLOAT64_T__)
    if (t == meta::dealias(^^float64_alias))
    {
        return "std::float64_t";
    }
#endif
#if defined(__STDCPP_FLOAT128_T__)
    if (t == meta::dealias(^^float128_alias))
    {
        return "std::float128_t";
    }
#endif
#if defined(__STDCPP_BFLOAT16_T__)
    if (t == meta::dealias(^^bfloat16_alias))
    {
        return "std::bfloat16_t";
    }
#endif
#if defined(__SIZEOF_INT128__)
    if (t == meta::dealias(^^int128_alias))
    {
        return "__int128";
    }
    if (t == meta::dealias(^^uint128_alias))
    {
        return "unsigned __int128";
    }
#endif
    return {};
}

consteval void append_type(name_builder& b, meta::info t)
{
    t = meta::dealias(t);

    // Top-level cv-qualifiers (never set on function types; those are below).
    if (meta::is_const_type(t) || meta::is_volatile_type(t))
    {
        append_type(b, meta::remove_cv(t));
        if (meta::is_const_type(t))
        {
            b.out += " const";
        }
        if (meta::is_volatile_type(t))
        {
            b.out += " volatile";
        }
        return;
    }

    if (meta::is_lvalue_reference_type(t))
    {
        append_type(b, meta::remove_reference(t));
        b.out += "&";
        return;
    }
    if (meta::is_rvalue_reference_type(t))
    {
        append_type(b, meta::remove_reference(t));
        b.out += "&&";
        return;
    }

    if (meta::is_pointer_type(t))
    {
        append_type(b, meta::remove_pointer(t));
        b.out += "*";
        return;
    }

    if (meta::is_member_pointer_type(t))
    {
        append_type(b, meta::extract<meta::info>(meta::substitute(^^member_pointer_member, {
                                                                                               t})));
        b.out += " ";
        append_type(b, meta::extract<meta::info>(meta::substitute(^^member_pointer_class, {
                                                                                              t})));
        b.out += "::*";
        return;
    }

    if (meta::is_array_type(t))
    {
        // Print a run of array dimensions in C++ order: int[2][3].
        std::string dims;
        while (meta::is_array_type(t))
        {
            dims += "[";
            if (meta::is_bounded_array_type(t))
            {
                append_unsigned(dims, meta::extent(t), 10);
            }
            dims += "]";
            t = meta::dealias(meta::remove_extent(t));
        }
        append_type(b, t);
        b.out += dims;
        return;
    }

    if (meta::is_function_type(t))
    {
        append_type(b, meta::return_type_of(t));
        b.out += "(";
        bool first = true;
        for (meta::info p : meta::parameters_of(t))
        {
            if (!first)
            {
                b.out += ",";
            }
            first = false;
            append_type(b, p);
        }
        if (meta::is_vararg_function(t))
        {
            if (!first)
            {
                b.out += ",";
            }
            b.out += "...";
        }
        b.out += ")";
        if (meta::is_const(t))
        {
            b.out += " const";
        }
        if (meta::is_volatile(t))
        {
            b.out += " volatile";
        }
        if (meta::is_lvalue_reference_qualified(t))
        {
            b.out += " &";
        }
        else if (meta::is_rvalue_reference_qualified(t))
        {
            b.out += " &&";
        }
        if (meta::is_noexcept(t))
        {
            b.out += " noexcept";
        }
        return;
    }

    if (meta::is_fundamental_type(t))
    {
        std::string_view name = fundamental_name(t, b.opt);
        if (name.empty())
        {
            unsupported("unknown compiler-specific fundamental type");
            return;
        }
        b.out += name;
        return;
    }

    if (meta::is_class_type(t) || meta::is_union_type(t) || meta::is_enum_type(t))
    {
        append_qualified(b, t);
        return;
    }

    unsupported("unsupported kind of type");
}

} // namespace detail

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

// Canonical, compiler-independent spelling of a type. Only usable during
// constant evaluation (it returns a std::string).
consteval std::string canonical_name(std::meta::info type, options opt = {})
{
    if (!std::meta::is_type(type))
    {
        detail::unsupported("portable_id expects a reflection of a type, e.g. ^^int");
    }
    detail::name_builder b{.out = {}, .opt = opt};
    detail::append_type(b, type);
    return b.out;
}

// Portable 64-bit ID of the reflected type: type_id(^^T), type_id(^^T, fixed_width).
consteval id_type type_id(std::meta::info type, options opt = {})
{
    return detail::fnv1a64(canonical_name(type, opt));
}

// Portable 64-bit ID of T: type_id<T>(), type_id<T, fixed_width>().
template <class T, options Opt = options{}>
consteval id_type type_id()
{
    return type_id(^^T, Opt);
}

template <class T, options Opt = options{}>
inline constexpr id_type type_id_v = type_id(^^T, Opt);

// The canonical name as a string with static storage duration, usable at
// run time (for logging, or for checking two types really are different).
template <class T, options Opt = options{}>
inline constexpr std::string_view type_name_v = std::define_static_string(canonical_name(^^T, Opt));

} // namespace portable_id
