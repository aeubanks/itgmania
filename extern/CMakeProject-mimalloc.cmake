if(NOT (LINUX OR APPLE OR (WIN32 AND MSVC)))
  return()
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/mimalloc/CMakeLists.txt")
  message(
    FATAL_ERROR
      "extern/mimalloc submodule is not initialized. Run 'git submodule update --init extern/mimalloc'."
  )
endif()

set(MI_OVERRIDE ON CACHE BOOL "" FORCE)
set(MI_OVERRIDE_CXX ON CACHE BOOL "" FORCE)
set(MI_BUILD_STATIC OFF CACHE BOOL "" FORCE)
set(MI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(MI_OPT_ARCH "OFF" CACHE STRING "" FORCE)
set(MI_NO_LIB_SUFFIX ON CACHE BOOL "" FORCE)

if(LINUX)
  set(MI_BUILD_OBJECT ON CACHE BOOL "" FORCE)
  set(MI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  # Disable transparent huge pages by default to avoid RSS bloat and page-fault
  # latency spikes; MIMALLOC_ALLOW_THP=1 still enables them at runtime.
  set(MI_ALLOW_THP "OFF" CACHE STRING "" FORCE)
  set(_mi_target mimalloc-obj)
elseif(APPLE)
  set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
  set(MI_BUILD_SHARED ON CACHE BOOL "" FORCE)
  set(MI_OSX_ZONE ON CACHE BOOL "" FORCE)
  set(MI_OSX_INTERPOSE ON CACHE BOOL "" FORCE)
  set(_mi_target mimalloc)
elseif(WIN32 AND MSVC)
  set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
  set(MI_BUILD_SHARED ON CACHE BOOL "" FORCE)
  set(MI_WIN_REDIRECT ON CACHE BOOL "" FORCE)
  set(_mi_target mimalloc)
endif()

add_subdirectory("mimalloc" "${CMAKE_CURRENT_BINARY_DIR}/mimalloc" EXCLUDE_FROM_ALL)

set_property(TARGET "${_mi_target}" PROPERTY FOLDER "External Libraries")
set_property(TARGET "${_mi_target}" PROPERTY COMPILE_WARNING_AS_ERROR OFF)
disable_project_warnings("${_mi_target}")
target_include_directories("${_mi_target}" SYSTEM INTERFACE
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/mimalloc/include>")

if(APPLE)
  set_target_properties(mimalloc PROPERTIES
    MACOSX_RPATH ON
    INSTALL_NAME_DIR "@rpath"
    VERSION ""
    SOVERSION "")
elseif(WIN32 AND MSVC)
  string(TOLOWER "${CMAKE_GENERATOR_PLATFORM}" _mi_generator_platform)
  string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _mi_processor)
  if(_mi_generator_platform STREQUAL "arm64ec")
    set(_mi_redirect_suffix "-arm64ec")
  elseif(_mi_generator_platform STREQUAL "arm64")
    set(_mi_redirect_suffix "-arm64")
  elseif(_mi_generator_platform STREQUAL "x64")
    set(_mi_redirect_suffix "")
  elseif(_mi_generator_platform MATCHES "^(x86|win32)$")
    set(_mi_redirect_suffix "32")
  elseif(_mi_processor MATCHES "^(x86|i[3456]86)$" OR CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(_mi_redirect_suffix "32")
  elseif(_mi_processor MATCHES "^(x86_64|x64|amd64)$")
    set(_mi_redirect_suffix "")
  elseif(_mi_processor STREQUAL "arm64ec")
    set(_mi_redirect_suffix "-arm64ec")
  elseif(_mi_processor MATCHES "^(aarch64|arm64|armv[89].?)$")
    set(_mi_redirect_suffix "-arm64")
  else()
    message(FATAL_ERROR
      "Unsupported Windows architecture for mimalloc redirect DLL: "
      "CMAKE_GENERATOR_PLATFORM='${CMAKE_GENERATOR_PLATFORM}', "
      "CMAKE_SYSTEM_PROCESSOR='${CMAKE_SYSTEM_PROCESSOR}'")
  endif()

  set(_mi_redirect_dll
    "${CMAKE_CURRENT_SOURCE_DIR}/mimalloc/bin/mimalloc-redirect${_mi_redirect_suffix}.dll")
  if(NOT EXISTS "${_mi_redirect_dll}")
    message(FATAL_ERROR "Expected mimalloc redirect DLL not found: ${_mi_redirect_dll}")
  endif()
  set(SM_MIMALLOC_REDIRECT_DLL "${_mi_redirect_dll}" CACHE INTERNAL
    "Path to mimalloc Windows redirect DLL")
endif()
