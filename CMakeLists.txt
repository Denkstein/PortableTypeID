cmake_minimum_required(VERSION 3.25)

project(PortableTypeID VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CheckCXXSourceCompiles)
include(CTest)

set(PORTABLE_TYPE_ID_CXX_STANDARD_FLAGS "" CACHE STRING
    "Override compiler flags for C++26 mode when CMake does not recognize it")
if("cxx_std_26" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
    set(_portable_type_id_cmake_knows_cxx_26 TRUE)
else()
    set(_portable_type_id_cmake_knows_cxx_26 FALSE)
    if(PORTABLE_TYPE_ID_CXX_STANDARD_FLAGS)
        separate_arguments(_portable_type_id_standard_flags NATIVE_COMMAND
            "${PORTABLE_TYPE_ID_CXX_STANDARD_FLAGS}")
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(_portable_type_id_standard_flags -std=c++26)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|IntelLLVM")
        set(_portable_type_id_standard_flags -std=c++2c)
    elseif(MSVC)
        set(_portable_type_id_standard_flags /std:c++latest)
    else()
        message(FATAL_ERROR
            "CMake does not know how to enable C++26 for this compiler. Set "
            "PORTABLE_TYPE_ID_CXX_STANDARD_FLAGS to its C++26 option.")
    endif()
endif()

set(PORTABLE_TYPE_ID_REFLECTION_FLAGS "" CACHE STRING
    "Additional compiler flags required to enable C++26 static reflection")
separate_arguments(_portable_type_id_reflection_flags NATIVE_COMMAND
    "${PORTABLE_TYPE_ID_REFLECTION_FLAGS}")

set(_portable_type_id_reflection_probe
    "#include <meta>\nstatic_assert(std::meta::is_type(^^int));\nint main() {}")
set(_portable_type_id_saved_required_flags "${CMAKE_REQUIRED_FLAGS}")
if(_portable_type_id_cmake_knows_cxx_26)
    # Use C++26 only for the feature probe; restore the user's settings below.
    if(DEFINED CMAKE_CXX_STANDARD)
        set(_portable_type_id_had_cxx_standard TRUE)
        set(_portable_type_id_saved_cxx_standard "${CMAKE_CXX_STANDARD}")
    else()
        set(_portable_type_id_had_cxx_standard FALSE)
    endif()
    if(NOT DEFINED CMAKE_CXX_STANDARD OR CMAKE_CXX_STANDARD LESS 26)
        set(CMAKE_CXX_STANDARD 26)
    endif()

    if(DEFINED CMAKE_CXX_STANDARD_REQUIRED)
        set(_portable_type_id_had_cxx_standard_required TRUE)
        set(_portable_type_id_saved_cxx_standard_required
            "${CMAKE_CXX_STANDARD_REQUIRED}")
    else()
        set(_portable_type_id_had_cxx_standard_required FALSE)
    endif()
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()
foreach(_flag IN LISTS _portable_type_id_standard_flags
        _portable_type_id_reflection_flags)
    string(APPEND CMAKE_REQUIRED_FLAGS " ${_flag}")
endforeach()
unset(PORTABLE_TYPE_ID_REFLECTION_WITH_CONFIGURED_FLAGS CACHE)
unset(PORTABLE_TYPE_ID_REFLECTION_WITH_GCC_FLAG CACHE)
check_cxx_source_compiles(
    "${_portable_type_id_reflection_probe}"
    PORTABLE_TYPE_ID_REFLECTION_WITH_CONFIGURED_FLAGS
)
set(CMAKE_REQUIRED_FLAGS "${_portable_type_id_saved_required_flags}")

set(_portable_type_id_selected_reflection_flags
    ${_portable_type_id_reflection_flags})
if(NOT PORTABLE_TYPE_ID_REFLECTION_WITH_CONFIGURED_FLAGS
   AND NOT _portable_type_id_reflection_flags
   AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(CMAKE_REQUIRED_FLAGS "${_portable_type_id_saved_required_flags}")
    foreach(_flag IN LISTS _portable_type_id_standard_flags)
        string(APPEND CMAKE_REQUIRED_FLAGS " ${_flag}")
    endforeach()
    string(APPEND CMAKE_REQUIRED_FLAGS " -freflection")
    check_cxx_source_compiles(
        "${_portable_type_id_reflection_probe}"
        PORTABLE_TYPE_ID_REFLECTION_WITH_GCC_FLAG
    )
    set(CMAKE_REQUIRED_FLAGS "${_portable_type_id_saved_required_flags}")
    if(PORTABLE_TYPE_ID_REFLECTION_WITH_GCC_FLAG)
        set(_portable_type_id_selected_reflection_flags -freflection)
    endif()
endif()

if(_portable_type_id_cmake_knows_cxx_26)
    if(_portable_type_id_had_cxx_standard)
        set(CMAKE_CXX_STANDARD "${_portable_type_id_saved_cxx_standard}")
    else()
        unset(CMAKE_CXX_STANDARD)
    endif()
    if(_portable_type_id_had_cxx_standard_required)
        set(CMAKE_CXX_STANDARD_REQUIRED
            "${_portable_type_id_saved_cxx_standard_required}")
    else()
        unset(CMAKE_CXX_STANDARD_REQUIRED)
    endif()
endif()

if(NOT PORTABLE_TYPE_ID_REFLECTION_WITH_CONFIGURED_FLAGS
   AND NOT PORTABLE_TYPE_ID_REFLECTION_WITH_GCC_FLAG)
    message(FATAL_ERROR
        "The selected compiler does not provide the required C++26 static "
        "reflection API (<meta> and ^^int). If reflection requires compiler "
        "options, set PORTABLE_TYPE_ID_REFLECTION_FLAGS.")
endif()

add_library(PortableTypeID INTERFACE)
add_library(PortableTypeID::PortableTypeID ALIAS PortableTypeID)

if(_portable_type_id_cmake_knows_cxx_26)
    target_compile_features(PortableTypeID INTERFACE cxx_std_26)
else()
    target_compile_options(PortableTypeID INTERFACE
        ${_portable_type_id_standard_flags})
endif()
target_include_directories(PortableTypeID INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
if(_portable_type_id_selected_reflection_flags)
    target_compile_options(PortableTypeID INTERFACE
        ${_portable_type_id_selected_reflection_flags})
endif()

if(BUILD_TESTING)
    add_executable(portable_type_id_tests Test.cpp)
    target_link_libraries(portable_type_id_tests PRIVATE PortableTypeID::PortableTypeID)
    add_test(NAME portable_type_id_tests COMMAND portable_type_id_tests)
endif()

install(
    TARGETS PortableTypeID
    EXPORT PortableTypeIDTargets
)
install(
    FILES PortableTypeID.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(
    EXPORT PortableTypeIDTargets
    FILE PortableTypeIDTargets.cmake
    NAMESPACE PortableTypeID::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PortableTypeID
)

configure_package_config_file(
    cmake/PortableTypeIDConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/PortableTypeIDConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PortableTypeID
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/PortableTypeIDConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(
    FILES
        ${CMAKE_CURRENT_BINARY_DIR}/PortableTypeIDConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/PortableTypeIDConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PortableTypeID
)
