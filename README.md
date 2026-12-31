# PortableTypeID

PortableTypeID is a header-only C++26 library for producing compile-time type
names and 64-bit type IDs from C++ static reflection. It creates its own
canonical type spelling instead of relying on implementation-defined
reflection output, then hashes that spelling with 64-bit FNV-1a.

The header has no runtime dependencies. The build and tests require a compiler
with the C++26 static reflection implementation described below.

## Requirements

- A C++26 compiler with P2996 static reflection support, including the
  `<meta>` header.
- CMake 3.25 or newer.

The header uses the C++26 draft reflection API. Other compilers, including
current P2996 development forks, are not currently supported; see the notes at
the top of [`PortableTypeID.hpp`](PortableTypeID.hpp) for known differences.

## Build and test

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=g++-16
cmake --build build
ctest --test-dir build --output-on-failure
```

Configuration checks that the selected compiler provides the required
reflection API. GCC's `-freflection` flag is tried automatically when needed;
other compilers can provide required reflection options with
`PORTABLE_TYPE_ID_REFLECTION_FLAGS`. If CMake does not yet know the compiler's
C++26 mode, common compiler defaults are used; override them with
`PORTABLE_TYPE_ID_CXX_STANDARD_FLAGS` when needed. For example:

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=your-cxx \
  -DPORTABLE_TYPE_ID_CXX_STANDARD_FLAGS=-std=c++26 \
  -DPORTABLE_TYPE_ID_REFLECTION_FLAGS=-freflection
```

To install the header and CMake package:

```sh
cmake --install build --prefix /your/install/prefix
```

## Use from a CMake project

After installation, make the install prefix discoverable by CMake (for example
with `-DCMAKE_PREFIX_PATH=/your/install/prefix`), then link the exported
interface target:

```cmake
find_package(PortableTypeID CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE PortableTypeID::PortableTypeID)
```

The target supplies the include directory, requests C++26, and propagates any
reflection option needed by the selected compiler. You can also use the
library directly by adding the repository or installed `include` directory
to your include path and passing the appropriate compiler options.

## API

```cpp
#include <PortableTypeID.hpp>

struct Widget {};

constexpr auto widget_id = portable_id::type_id_v<Widget>;
constexpr auto widget_name = portable_id::type_name_v<Widget>;

static_assert(portable_id::type_id<int>() != portable_id::type_id<long>());
```

`type_name_v<T>` is a `std::string_view` with static storage duration.
`type_id<T>()` and `type_id_v<T>` provide the corresponding `std::uint64_t`
ID. The reflection-based overloads `canonical_name(^^T)` and
`type_id(^^T)` are also available.

By default, aliases resolve to their underlying type. For example,
`std::int64_t` may be named `long` on one platform and `long long` on
another. If integer types in your API are written using `<cstdint>` fixed-width
aliases, opt into stable alias names:

```cpp
using portable_id::fixed_width;

constexpr auto name = portable_id::type_name_v<std::int64_t, fixed_width>;
constexpr auto id = portable_id::type_id<std::int64_t, fixed_width>();
```

The same options must be used when comparing IDs. The option makes IDs for
fixed-width aliases portable, while the names of built-in integer types can
then vary by platform.

## Portability and limitations

- IDs are computed from canonical names using FNV-1a. This provides stable
  identifiers, not collision resistance or cryptographic security.
- Different types with the same canonical spelling (for example, unrelated
  user-defined types in different builds that reuse the same qualified name)
  produce the same ID. Keep type names and the selected options consistent
  across systems that exchange IDs.
- Lambdas/closures, unnamed types, and local classes do not have portable
  names and produce a compile-time diagnostic.
- Some non-type template arguments are unsupported. See the limitation list
  and diagnostics in [`PortableTypeID.hpp`](PortableTypeID.hpp).

## License

The project is dedicated to the public domain under [CC0 1.0](LICENSE).
