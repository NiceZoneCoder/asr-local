cmake_minimum_required(VERSION 3.20)

# CMP0091: 让 CMAKE_MSVC_RUNTIME_LIBRARY 生效（否则 sherpa-onnx 的 /MT /MD 选择通过
# try_compile 时会报 'MultiThreadedDLLDebug' not known）。必须在第一次 project() 之前。
if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
endif()

project(rtVideoSub LANGUAGES C CXX)

# CMake 4.x 不再接受 cmake_minimum_required(VERSION < 3.5)；
# 部分子模块（如 cpu_features 3.0）会触发错误。此变量允许降低检查下限。
if(NOT CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM "3.5" CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# rtVideoSub 根 CMake
#
# 结构：
#   github/sherpa-onnx/   ← 上游源码，我们 add_subdirectory 引入
#   rtvideosub/           ← 我们自己的前端（Qt5 UI、WASAPI、翻译、ASR 封装）
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# sherpa-onnx 集成
#
# 前提：
#   1) 工具链是 MinGW 64-bit（SEH）。sherpa-onnx 在 Windows 上通过 MSVC 预编译的
#      ONNX Runtime DLL + .lib 工作；MinGW 64-bit 能消费 COFF 格式的 import lib
#      里 C 符号，ORT C API 是纯 C，可以跨编译器。
#   2) BUILD_SHARED_LIBS 必须 ON —— MSVC 静态库不能链到 MinGW。
#   3) sherpa-onnx 的 `cmake/onnxruntime.cmake` 在 Windows 分支里用
#      `CMAKE_VS_PLATFORM_NAME` 强校验架构；MinGW Makefiles 生成器默认不设置
#      该变量，会走到 FATAL_ERROR。这里手动置位让它进入 x64 分支。
# ---------------------------------------------------------------------------

if(WIN32)
    # 让 sherpa-onnx 的 onnxruntime-win-x64.cmake 通过架构校验
    set(CMAKE_VS_PLATFORM_NAME "x64")

    # sherpa-onnx 的传递依赖 simple-sentencepiece 在 WIN32 分支下用 MSVC 的
    # `/std:c++14` 标志做 check_cxx_compiler_flag；MinGW 不认识 → 永远失败。
    # 强行告诉 CMake "已通过"，GCC 7.3 本身就支持 C++17。
    set(SBPE_COMPILER_SUPPORTS_CXX14 ON CACHE INTERNAL "" FORCE)

    # <math.h> 的 M_LN2/M_PI 等常量在 MSVC 与 MinGW 下都需要此宏；openfst 用到 M_LN2。
    add_compile_definitions(_USE_MATH_DEFINES)
endif()

# 必须动态库
set(BUILD_SHARED_LIBS ON CACHE BOOL "Build shared libraries" FORCE)

# sherpa-onnx 的 MSVC runtime library 生成表达式在 DLL 分支有 bug
# （它拼出 "MultiThreadedDLLDebug"，CMake 只认 "MultiThreadedDebugDLL"）。
# 我们在加入它之前先把这个变量设好，sherpa-onnx 就不会再覆盖。
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY
        "$<IF:$<CONFIG:Debug>,MultiThreadedDebugDLL,MultiThreadedDLL>")
endif()

# 关闭本项目用不到的模块，缩短首编译时间与产物体积
set(SHERPA_ONNX_ENABLE_TTS                  OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_ENABLE_SPEAKER_DIARIZATION  OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_ENABLE_WEBSOCKET            OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_ENABLE_PORTAUDIO            OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_ENABLE_BINARY               OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_ENABLE_C_API                OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_ENABLE_JNI                  OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_ENABLE_TESTS                OFF CACHE BOOL "" FORCE)
set(SHERPA_ONNX_BUILD_C_API_EXAMPLES        OFF CACHE BOOL "" FORCE)

# MinGW 下用动态 CRT（msvcrt.dll），避免与 MSVC ORT 的 /MT 静态 CRT 冲突
set(SHERPA_ONNX_USE_STATIC_CRT              OFF CACHE BOOL "" FORCE)

add_subdirectory(github/sherpa-onnx)

# ---------------------------------------------------------------------------
# CTranslate2 集成（M3 翻译）
#
# 后端：OpenBLAS 预编译包（github/openblas/），无需 Intel MKL / CUDA。
# 预编译 DLL：github/openblas/bin/libopenblas.dll
# ---------------------------------------------------------------------------

# 预设 OpenBLAS 路径，绕过 CT2 的 find_path/find_library
set(OPENBLAS_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/github/openblas/include"
    CACHE PATH "OpenBLAS include dir (prebuilt)" FORCE)
set(OPENBLAS_LIBRARY "${CMAKE_SOURCE_DIR}/github/openblas/libopenblas.lib"
    CACHE FILEPATH "OpenBLAS import library (prebuilt)" FORCE)
set(WITH_OPENBLAS ON  CACHE BOOL "" FORCE)
set(WITH_MKL     OFF CACHE BOOL "" FORCE)
set(WITH_DNNL    OFF CACHE BOOL "" FORCE)
set(WITH_RUY     OFF CACHE BOOL "" FORCE)
set(WITH_CUDA    OFF CACHE BOOL "" FORCE)
set(WITH_HIP     OFF CACHE BOOL "" FORCE)

set(CT2_BUILD_TESTS           OFF CACHE BOOL "" FORCE)
set(CT2_BUILD_BENCHMARKS      OFF CACHE BOOL "" FORCE)
set(CT2_BUILD_CLI_TOOLS       OFF CACHE BOOL "" FORCE)
set(CT2_BUILD_PYTHON_BINDINGS OFF CACHE BOOL "" FORCE)
# 使用 MSVC OpenMP 运行时 (vcomp.lib)，而不是 Intel OpenMP
set(OPENMP_RUNTIME "COMP" CACHE STRING "OpenMP runtime" FORCE)

add_subdirectory(github/ctranslate2)

# ---------------------------------------------------------------------------
# SentencePiece（NLLB-200 分词，M3）
#
# FetchContent 在首次 configure 时自动下载 v0.2.0。
# 若网络受限，可手动 git clone 到 github/sentencepiece/ 后
# 将 FetchContent_Declare/MakeAvailable 改为 add_subdirectory。
# ---------------------------------------------------------------------------

include(FetchContent)
FetchContent_Declare(
    sentencepiece
    GIT_REPOSITORY https://github.com/google/sentencepiece.git
    GIT_TAG        v0.2.0
    GIT_SHALLOW    TRUE
)
set(SPM_ENABLE_SHARED     OFF CACHE BOOL "" FORCE)
set(SPM_BUILD_TEST        OFF CACHE BOOL "" FORCE)
set(SPM_ENABLE_TCMALLOC   OFF CACHE BOOL "" FORCE)
# 与其他库保持 DLL CRT，避免 /MT 冲突
set(SPM_MSVC_STATIC_CRT   OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(sentencepiece)

# ---------------------------------------------------------------------------
# 我们的前端
# ---------------------------------------------------------------------------
add_subdirectory(rtvideosub)
