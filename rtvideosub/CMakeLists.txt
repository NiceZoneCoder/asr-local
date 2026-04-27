cmake_minimum_required(VERSION 3.20)

# ---------------------------------------------------------------------------
# rtvideosub — Qt5 前端 + 业务逻辑
# ---------------------------------------------------------------------------

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(MSVC)
    add_compile_options(/utf-8 /W3 /permissive-)
    add_compile_definitions(_UNICODE UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra)
    if(WIN32)
        add_compile_definitions(_UNICODE UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
        # MinGW 源码按 UTF-8 编码
        add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
    endif()
endif()

find_package(Qt5 5.12 COMPONENTS Core Gui Widgets Network REQUIRED)

# ---------------------------------------------------------------------------
# rtvs_audio  — 音频采集、重采样、WAV 写入（M1）
# ---------------------------------------------------------------------------

set(RTVS_AUDIO_SOURCES
    src/audio/AudioSource.h
    src/audio/WasapiLoopbackSource.h
    src/audio/WasapiLoopbackSource.cpp
    src/audio/Resampler.h
    src/audio/Resampler.cpp
    src/audio/WavWriter.h
    src/audio/WavWriter.cpp
)

add_library(rtvs_audio STATIC ${RTVS_AUDIO_SOURCES})
target_include_directories(rtvs_audio PUBLIC src)
if(WIN32)
    # ole32/oleaut32/uuid: COM 基础；ksuser: KSDATAFORMAT_SUBTYPE_* GUID；
    # mmdevapi: IMMDeviceEnumerator 等 IID / CLSID（MSVC 需要显式链）
    target_link_libraries(rtvs_audio PUBLIC ole32 oleaut32 uuid ksuser mmdevapi)
endif()

# ---------------------------------------------------------------------------
# rtvs_asr  — sherpa-onnx 流式 ASR 的薄封装（M2）
# ---------------------------------------------------------------------------

set(RTVS_ASR_SOURCES
    src/asr/IAsrEngine.h
    src/asr/SherpaOnnxStreamingAsr.h
    src/asr/SherpaOnnxStreamingAsr.cpp
)

add_library(rtvs_asr STATIC ${RTVS_ASR_SOURCES})
target_include_directories(rtvs_asr PUBLIC src)

# sherpa-onnx-core 是 sherpa-onnx 根 CMake 暴露的目标；add_subdirectory 之后即可用
if(TARGET sherpa-onnx-core)
    target_link_libraries(rtvs_asr PUBLIC sherpa-onnx-core)
    # sherpa-onnx 的 public 头文件用法是 `#include "sherpa-onnx/csrc/xxx.h"`，
    # 需把 sherpa-onnx 仓库根目录加进 include path。
    target_include_directories(rtvs_asr PRIVATE
        "${CMAKE_SOURCE_DIR}/github/sherpa-onnx"
    )
else()
    message(FATAL_ERROR "未找到 sherpa-onnx-core 目标；检查根 CMake 是否 add_subdirectory(github/sherpa-onnx)")
endif()

# ---------------------------------------------------------------------------
# rtvs_translate  — CTranslate2 + NLLB-200 翻译封装（M3）
# ---------------------------------------------------------------------------

set(RTVS_TRANSLATE_SOURCES
    src/translate/ITranslateEngine.h
    src/translate/CTranslate2NllbTranslator.h
    src/translate/CTranslate2NllbTranslator.cpp
    src/translate/CloudTranslator.h
    src/translate/CloudTranslator.cpp
)

add_library(rtvs_translate STATIC ${RTVS_TRANSLATE_SOURCES})
target_include_directories(rtvs_translate PUBLIC src)

if(TARGET ctranslate2)
    target_link_libraries(rtvs_translate PUBLIC ctranslate2 Qt5::Network)
else()
    message(FATAL_ERROR "未找到 ctranslate2 目标；检查根 CMake add_subdirectory(github/ctranslate2)")
endif()

if(TARGET sentencepiece-static)
    target_link_libraries(rtvs_translate PUBLIC sentencepiece-static)
    target_include_directories(rtvs_translate PUBLIC "${sentencepiece_SOURCE_DIR}/src")
elseif(TARGET sentencepiece)
    target_link_libraries(rtvs_translate PUBLIC sentencepiece)
    target_include_directories(rtvs_translate PUBLIC "${sentencepiece_SOURCE_DIR}/src")
else()
    message(FATAL_ERROR "未找到 sentencepiece(-static) 目标；检查根 CMake FetchContent_MakeAvailable(sentencepiece)")
endif()

# ---------------------------------------------------------------------------
# rtvs_pipeline  — Qt 信号槽管线编排（M4）
# ---------------------------------------------------------------------------

set(RTVS_PIPELINE_SOURCES
    src/pipeline/ISubtitlePipeline.h
    src/pipeline/SignalSlotPipeline.h
    src/pipeline/SignalSlotPipeline.cpp
)

add_library(rtvs_pipeline STATIC ${RTVS_PIPELINE_SOURCES})
target_include_directories(rtvs_pipeline PUBLIC src)
target_link_libraries(rtvs_pipeline PUBLIC
    Qt5::Core Qt5::Gui Qt5::Widgets
    rtvs_audio rtvs_asr rtvs_translate
)

# ---------------------------------------------------------------------------
# rtvideosub  — Qt5 主程序（M0 骨架；M4 将接入 pipeline）
# ---------------------------------------------------------------------------

set(RTVS_UI_SOURCES
    src/ui/MainWindow.cpp
    src/ui/MainWindow.h
    src/ui/SubtitleOverlay.cpp
    src/ui/SubtitleOverlay.h
)

add_executable(rtvideosub WIN32
    src/main.cpp
    ${RTVS_UI_SOURCES}
)
target_link_libraries(rtvideosub PRIVATE
    Qt5::Core Qt5::Gui Qt5::Widgets
    rtvs_pipeline
)

# ---------------------------------------------------------------------------
# rtvs_probe  — 控制台探针：录 N 秒系统声音到 WAV（M1 交付物）
# ---------------------------------------------------------------------------

add_executable(rtvs_probe
    tools/audio_probe/main.cpp
)
target_link_libraries(rtvs_probe PRIVATE rtvs_audio)

# ---------------------------------------------------------------------------
# rtvs_asr_demo  — 控制台探针：WASAPI loopback → sherpa-onnx 流式 ASR（M2 交付物）
# ---------------------------------------------------------------------------

add_executable(rtvs_asr_demo
    tools/asr_demo/main.cpp
)
target_link_libraries(rtvs_asr_demo PRIVATE rtvs_audio rtvs_asr)

# ---------------------------------------------------------------------------
# rtvs_translate_demo  — 控制台探针：stdin → NLLB 翻译 → stdout（M3 交付物）
# ---------------------------------------------------------------------------

add_executable(rtvs_translate_demo
    tools/translate_demo/main.cpp
)
target_link_libraries(rtvs_translate_demo PRIVATE rtvs_translate)

# ---------------------------------------------------------------------------
# 部署：windeployqt（仅 GUI 目标）+ MinGW 运行时（所有 Windows 目标）
# ---------------------------------------------------------------------------

# 预计算 MinGW 运行时 DLL 列表
set(_mingw_runtime_dlls "")
if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    get_filename_component(_gcc_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(_dll libgcc_s_dw2-1.dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
        if(EXISTS "${_gcc_dir}/${_dll}")
            list(APPEND _mingw_runtime_dlls "${_gcc_dir}/${_dll}")
        endif()
    endforeach()
endif()

function(rtvs_deploy_mingw_runtime target_name)
    if(_mingw_runtime_dlls)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${_mingw_runtime_dlls}
                    "$<TARGET_FILE_DIR:${target_name}>"
            COMMENT "拷贝 MinGW 运行时 DLL → ${target_name}"
        )
    endif()
endfunction()

# FetchContent 把 ONNX Runtime 解压在 ${CMAKE_BINARY_DIR}/_deps/onnxruntime-src/lib/；
# 把 .dll 拷到指定 target 的输出目录，exe 直接就能跑。
function(rtvs_deploy_onnxruntime target_name)
    set(_ort_dll_dir "${CMAKE_BINARY_DIR}/_deps/onnxruntime-src/lib")
    file(GLOB _ort_dlls "${_ort_dll_dir}/*.dll")
    if(_ort_dlls)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${_ort_dlls}
                    "$<TARGET_FILE_DIR:${target_name}>"
            COMMENT "拷贝 onnxruntime DLL → ${target_name}"
        )
    endif()
endfunction()

# 把 ctranslate2.dll + libopenblas.dll 拷到目标输出目录
function(rtvs_deploy_ctranslate2 target_name)
    if(TARGET ctranslate2)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:ctranslate2>"
                    "$<TARGET_FILE_DIR:${target_name}>"
            COMMENT "拷贝 ctranslate2.dll → ${target_name}"
        )
    endif()
    set(_openblas_dll "${CMAKE_SOURCE_DIR}/github/openblas/bin/libopenblas.dll")
    if(EXISTS "${_openblas_dll}")
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_openblas_dll}"
                    "$<TARGET_FILE_DIR:${target_name}>"
            COMMENT "拷贝 libopenblas.dll → ${target_name}"
        )
    endif()
endfunction()

if(WIN32)
    get_target_property(_qmake_bin Qt5::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_bin}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")

    if(WINDEPLOYQT_EXECUTABLE)
        # 对单配置生成器（MinGW Makefiles）用 CMAKE_BUILD_TYPE；
        # 对多配置生成器（VS）用生成表达式 $<CONFIG:Debug>
        set(_windeployqt_mode "$<IF:$<CONFIG:Debug>,--debug,--release>")
        add_custom_command(TARGET rtvideosub POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    ${_windeployqt_mode}
                    --no-translations
                    --no-system-d3d-compiler
                    "$<TARGET_FILE:rtvideosub>"
            COMMENT "windeployqt: 拷贝 Qt 运行时"
        )
    else()
        message(WARNING "未找到 windeployqt，运行时可能缺少 Qt DLL")
    endif()

    rtvs_deploy_mingw_runtime(rtvideosub)
    rtvs_deploy_mingw_runtime(rtvs_probe)
    rtvs_deploy_mingw_runtime(rtvs_asr_demo)

    # ASR demo 和 Qt 主程序依赖 onnxruntime.dll。
    rtvs_deploy_onnxruntime(rtvs_asr_demo)
    rtvs_deploy_onnxruntime(rtvideosub)

    # Translate demo 和 Qt 主程序依赖 ctranslate2.dll + libopenblas.dll。
    rtvs_deploy_ctranslate2(rtvs_translate_demo)
    rtvs_deploy_ctranslate2(rtvideosub)
endif()
