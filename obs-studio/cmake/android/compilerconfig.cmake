# OBS CMake Android compiler configuration module
#
# NDK r30  clangCMAKE_<LANG>_COMPILER_ID = Clang
# cmake/common/compiler_common.cmake  clang

include_guard(GLOBAL)

include(ccache)
include(compiler_common)

add_compile_options(
  "$<$<COMPILE_LANG_AND_ID:C,Clang>:${_obs_clang_c_options}>"
  "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:${_obs_clang_cxx_options}>"
  -Wno-error=unused-command-line-argument
)

# APK  lib/<abi>/
set(CMAKE_POSITION_INDEPENDENT_CODE TRUE)

# Linux
# *  -fopenmp-simd / SIMDE_ENABLE_OPENMP  NDK  libc++  libomp
# SIMDe  NEON  OpenMP SIMD
# *  GNU   NDK  clang
add_compile_definitions($<$<CONFIG:DEBUG>:DEBUG> $<$<CONFIG:DEBUG>:_DEBUG>)
