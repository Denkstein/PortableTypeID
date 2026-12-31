// Build with GCC 16+:
//   g++-16  -std=c++26 -freflection Test.cpp -o test
//
// Every check is a static_assert, so a successful build is a passing test.
// The "golden" IDs are hard-coded: if they hold on two compilers, the IDs are
// identical across those compilers.

#include "PortableTypeID.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <print>
#include <string>
#include <type_traits>
#include <vector>

namespace app
{
struct Widget
{
    int value;
};
enum class Color : unsigned char
{
    red,
    green
};

template <class T, int N>
struct Buf
{
};

template <auto V>
struct Tag
{
};

template <template <class...> class C>
struct Wrap
{
};

struct Outer
{
    struct Inner
    {
    };

    template <class U>
    struct Nested
    {
    };
};

inline void callback(int)
{}

// Class types usable as template arguments (structural types).
struct Point
{
    int x;
    int y;
};

struct Point2
{
    int x;
    int y;
}; // same layout, different type

struct Base
{
    int id;
};

struct Derived : Base
{
    Point p;
    double scale;
};

struct Empty
{
};

struct WithEmpty : Empty
{
    [[no_unique_address]] Empty tag;
    int v;
};

struct Grid
{
    int cells[2][2];
};

struct Callbacks
{
    void (*fn)(int);
    bool enabled;
};

template <std::size_t N>
struct fixed_string
{
    char data[N];

    constexpr fixed_string(const char (&s)[N])
    {
        for (std::size_t i = 0; i < N; ++i)
        {
            data[i] = s[i];
        }
    }
};

template <fixed_string S>
struct Named
{
};
} // namespace app

namespace
{
struct Hidden
{
};
} // namespace

using portable_id::fixed_width;
using portable_id::type_id;
using portable_id::type_id_v;
using portable_id::type_name_v;

// --- Canonical names ------------------------------------------------------
static_assert(type_name_v<int> == "int");
static_assert(type_name_v<unsigned> == "unsigned int");
static_assert(type_name_v<std::nullptr_t> == "std::nullptr_t");
static_assert(type_name_v<const int*> == "int const*");
static_assert(type_name_v<int* const> == "int* const");
static_assert(type_name_v<const volatile int&> == "int const volatile&");
static_assert(type_name_v<int (*)[3]> == "int[3]*");
static_assert(type_name_v<int[2][3]> == "int[2][3]");
static_assert(type_name_v<int[]> == "int[]");
static_assert(type_name_v<int (&&)(char, ...)> == "int(char,...)&&");
static_assert(type_name_v<void (*)() noexcept> == "void() noexcept*");
static_assert(type_name_v<void(...)> == "void(...)");
static_assert(type_name_v < void(app::Widget::*)(int, ...) const&& noexcept > ==
              "void(int,...) const && noexcept app::Widget::*");
static_assert(type_name_v<int app::Widget::*> == "int app::Widget::*");
static_assert(type_name_v<void (app::Widget::*)(int) const&> == "void(int) const & app::Widget::*");

static_assert(type_name_v<app::Widget> == "app::Widget");
static_assert(type_name_v<app::Color> == "app::Color");
static_assert(type_name_v<app::Outer::Inner> == "app::Outer::Inner");
static_assert(type_name_v<app::Outer::Nested<int>> == "app::Outer::Nested<int>");
static_assert(type_name_v<Hidden> == "(anonymous namespace)::Hidden");

static_assert(type_name_v<app::Buf<double, -3>> == "app::Buf<double,(int)-3>");
static_assert(type_name_v<app::Tag<app::Color::green>> == "app::Tag<(app::Color)1>");
static_assert(type_name_v<app::Tag<true>> == "app::Tag<(bool)1>");
static_assert(type_name_v<app::Tag<'a'>> == "app::Tag<(char)97>");
static_assert(type_name_v<app::Tag<nullptr>> == "app::Tag<nullptr>");
static_assert(type_name_v<app::Tag<1.5>> == "app::Tag<(double)0x3ff8000000000000>");
static_assert(type_name_v<app::Tag<&app::callback>> == "app::Tag<&app::callback{void(int)}>");
static_assert(type_name_v<app::Wrap<std::vector>> == "app::Wrap<std::vector>");

// Standard library types: same spelling on libstdc++ and libc++, because the
// ABI namespaces (std::__cxx11, std::__1) are dropped.
static_assert(type_name_v<std::vector<int>> == "std::vector<int,std::allocator<int>>");
static_assert(type_name_v<std::string> == "std::basic_string<char,std::char_traits<char>,std::allocator<char>>");
static_assert([] {
    return std::string(type_name_v<std::array<int, 4>>) ==
           std::string("std::array<int,(") + std::string(type_name_v<std::size_t>) + ")4>";
}());

// --- Golden IDs (must be identical on every compiler) ------------------------
static_assert(type_id<int>() == 0x2b9fff192bd4c83eull);
static_assert(type_id<app::Widget>() == 0x5b876efc9898bae4ull);
static_assert(type_id<std::vector<int>>() == 0xb76a0f7aa7690987ull);
static_assert(type_id<std::string>() == 0x459f2ae37aa9e03full);

// --- Class-type template arguments -----------------------------------------
static_assert(type_name_v<app::Tag<app::Point{1, 2}>> == "app::Tag<(app::Point){(int)1,(int)2}>");
static_assert(type_name_v<app::Tag<app::Derived{{7}, {1, 2}, 0.5}>> ==
              "app::Tag<(app::Derived){{(int)7},{(int)1,(int)2},(double)0x3fe0000000000000}>");
static_assert(type_name_v<app::Tag<app::WithEmpty{{}, {}, 5}>> ==
              "app::Tag<(app::WithEmpty){(int)5}>"); // empty subobjects left out
static_assert(type_name_v<app::Tag<app::Grid{{{1, 2}, {3, 4}}}>> ==
              "app::Tag<(app::Grid){{{(int)1,(int)2},{(int)3,(int)4}}}>");
static_assert(type_name_v<app::Tag<app::Callbacks{&app::callback, true}>> ==
              "app::Tag<(app::Callbacks){&app::callback{void(int)},(bool)1}>");
static_assert([] {
    return std::string(type_name_v<app::Named<"hi">>) == "app::Named<(app::fixed_string<(" +
                                                             std::string(type_name_v<std::size_t>) +
                                                             ")3>){{(char)104,(char)105,(char)0}}>";
}());
static_assert(type_id<app::Tag<app::Point{1, 2}>>() == 0x5ab6f7326f4dc661ull);

// --- fixed_width option ----------------------------------------------------
// Integer types are named after the <cstdint> alias that denotes them.
static_assert(type_name_v<std::int8_t, fixed_width> == "std::int8_t");
static_assert(type_name_v<std::int16_t, fixed_width> == "std::int16_t");
static_assert(type_name_v<std::int32_t, fixed_width> == "std::int32_t");
static_assert(type_name_v<std::int64_t, fixed_width> == "std::int64_t");
static_assert(type_name_v<std::uint8_t, fixed_width> == "std::uint8_t");
static_assert(type_name_v<std::uint16_t, fixed_width> == "std::uint16_t");
static_assert(type_name_v<std::uint32_t, fixed_width> == "std::uint32_t");
static_assert(type_name_v<std::uint64_t, fixed_width> == "std::uint64_t");
static_assert(type_name_v<std::vector<std::int64_t>, fixed_width> ==
              "std::vector<std::int64_t,std::allocator<std::int64_t>>");
static_assert(type_name_v<std::int64_t const*, fixed_width> == "std::int64_t const*");

// Types that are never fixed-width aliases keep their names.
static_assert(type_name_v<char, fixed_width> == "char"); // int8_t is signed char
static_assert(type_name_v<bool, fixed_width> == "bool");
static_assert(type_name_v<char32_t, fixed_width> == "char32_t");
static_assert(type_name_v<app::Widget, fixed_width> == "app::Widget");

// The option changes nothing for types without integers in them...
static_assert(type_id<std::string, fixed_width>() == type_id<std::string>());
// ...and only affects IDs when it is asked for.
static_assert(type_id<std::int64_t, fixed_width>() != type_id<std::int64_t>());

// Golden IDs: identical on every platform, not just every compiler.
static_assert(type_id<std::int64_t, fixed_width>() == 0xef8b360a2cee43deull);
static_assert(type_id<std::vector<std::int64_t>, fixed_width>() == 0xb21e15ac26ca9ee9ull);

// std::size_t is std::uint64_t on Linux and Windows (64-bit), but not on macOS,
// where size_t is unsigned long and uint64_t is unsigned long long.
static_assert(!std::is_same_v<std::size_t, std::uint64_t> ||
              type_id<std::array<std::int32_t, 4>, fixed_width>() == 0x2fd9d5af3dc6ec84ull);

// --- Aliases give the same ID; distinct types give distinct IDs -------------
using MyInt = int;
static_assert(type_id<MyInt>() == type_id<int>());
static_assert(type_id(^^std::size_t) == type_id(^^decltype(sizeof 0)));
static_assert(type_id_v<int> == type_id<int>());

template <class... Ts>
struct type_list
{
};

// Returns "" if all IDs differ, otherwise names the first two types that share
// an ID, so a failing static_assert says which pair collided.
template <portable_id::options Opt = portable_id::options{}, class... Ts>
consteval std::string_view first_collision(type_list<Ts...>)
{
    portable_id::id_type ids[] = {type_id<Ts, Opt>()...};
    std::string_view names[] = {type_name_v<Ts, Opt>...};
    for (std::size_t i = 0; i < sizeof...(Ts); ++i)
    {
        for (std::size_t j = i + 1; j < sizeof...(Ts); ++j)
        {
            if (ids[i] == ids[j])
            {
                return std::define_static_string("same ID for \"" + std::string(names[i]) + "\" and \"" +
                                                 std::string(names[j]) + "\"");
            }
        }
    }
    return {};
}

using must_be_distinct =
    type_list<int, const int, int&, int&&, int*, int const*, int[3], int[], int(int), long, long long, unsigned long,
              char, signed char, unsigned char, void (app::Widget::*)(int), void (app::Widget::*)(int) const,
              void (app::Widget::*)(int)&, void (app::Widget::*)(int)&&, void(int), void(int) noexcept, void(int, ...),
              void(int, ...) noexcept, void (app::Widget::*)(int, ...) const&&, app::Tag<1>, app::Tag<1u>, app::Tag<1L>,
              app::Tag<-1>, app::Tag<true>, app::Tag<&app::callback>, app::Tag<app::Point{1, 2}>,
              app::Tag<app::Point{2, 1}>, app::Tag<app::Point2{1, 2}>, app::Tag<app::Derived{{7}, {1, 2}, 0.5}>,
              app::Tag<app::Derived{{8}, {1, 2}, 0.5}>, app::Named<"hi">, app::Named<"ho">, app::Named<"hi!">,
              app::Widget, app::Outer::Inner, Hidden, std::vector<int>, std::vector<long>, std::map<int, std::string>,
              std::unique_ptr<app::Widget>,
              // the remaining built-in integer and character types
              bool, wchar_t, char8_t, char16_t, char32_t, short, unsigned short, unsigned int, unsigned long long,
              std::vector<long long>, std::vector<unsigned long>, std::vector<unsigned long long>>;

constexpr std::string_view collision = first_collision(must_be_distinct{});
static_assert(collision.empty(), collision);

// Distinct types must stay distinct with the option too (e.g. long and
// long long are both 64-bit on Linux, but only one of them is std::int64_t).
constexpr std::string_view collision_fixed_width = first_collision<fixed_width>(must_be_distinct{});
static_assert(collision_fixed_width.empty(), collision_fixed_width);

// --- Things that must NOT compile (enable one at a time to see the error) ----
#if defined(EXPECT_ERROR_LAMBDA)
constexpr auto bad1 = type_id_v<decltype([] {})>;
#endif
#if defined(EXPECT_ERROR_REFERENCE_TO_OBJECT)
// A reference parameter bound to an object: encoding it by value would give
// two different objects with equal values the same ID, so it is rejected.
inline constexpr app::Point origin{0, 0};

template <const app::Point& P>
struct ByRef
{
};

constexpr auto bad3 = type_id_v<ByRef<origin>>;
#endif
#if defined(EXPECT_ERROR_LOCAL_CLASS)
consteval auto local()
{
    struct L
    {
    };

    return type_id<L>();
}

constexpr auto bad2 = local();
#endif

// Prints one row: the ID in hex, then the canonical name it was hashed from.
template <class T, portable_id::options Opt = portable_id::options{}>
void show()
{
    std::print("{:016x}  {}\n", type_id_v<T, Opt>, type_name_v<T, Opt>);
}

int main()
{
    // IDs are ordinary constants and can be used at run time.
    std::print("Types:\n");
    show<int>();
    show<std::string>();
    show<std::map<int, std::string>>();
    show<void (app::Widget::*)(int) const&>();
    show<app::Tag<&app::callback>>();

    std::print("\nClass-type template arguments:\n");
    show<app::Tag<app::Point{1, 2}>>();
    show<app::Tag<app::Point{2, 1}>>();               // different value, different ID
    show<app::Tag<app::Point2{1, 2}>>();              // same layout, different type
    show<app::Tag<app::Derived{{7}, {1, 2}, 0.5}>>(); // base class, nested class, double
    show<app::Tag<app::Grid{{{1, 2}, {3, 4}}}>>();    // 2-D array member
    show<app::Named<"hello">>();                      // compile-time string

    std::print("\nWith the fixed_width option:\n");
    show<std::int64_t>();
    show<std::int64_t, fixed_width>();
    show<std::map<std::int32_t, std::uint64_t>, fixed_width>();
    show<std::array<int, 4>, fixed_width>();
    show<app::Named<"hello">, fixed_width>(); // the size_t in fixed_string<N>
}
