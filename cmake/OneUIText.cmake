# The production text engine is mandatory, including for headless core tests.
set(_oneui_text_modules skparagraph skshaper skunicode_icu skunicode_core)
if(ONEUI_SKIA_MODE STREQUAL "msys2-dynamic")
    foreach(_header modules/skparagraph/include/Paragraph.h modules/skunicode/include/SkUnicode_icu.h src/core/SkLRUCache.h src/core/SkTHash.h)
        if(NOT EXISTS "${SKIA_ROOT}/include/skia/${_header}")
            message(FATAL_ERROR "Full OneUI text engine requires ${SKIA_ROOT}/include/skia/${_header}. The installed development Skia package is incomplete; do not mix headers from another revision. Build the pinned Skia and its text modules with the matching toolchain.")
        endif()
    endforeach()
    foreach(_module IN LISTS _oneui_text_modules)
        find_library(ONEUI_TEXT_${_module} NAMES ${_module} PATHS "${SKIA_ROOT}/lib" NO_DEFAULT_PATH REQUIRED)
        target_link_libraries(oneui_skia INTERFACE "${ONEUI_TEXT_${_module}}")
    endforeach()
    target_link_libraries(oneui_skia INTERFACE icuuc)
else()
    set(ONEUI_ICU_ROOT "${ONEUI_BUNDLED_SKIA_ROOT}/third_party/externals/icu")
    set(ONEUI_ICU_CHECK_ONLY ON)
    include("${CMAKE_CURRENT_LIST_DIR}/../scripts/apply-skia-patches.cmake")
    unset(ONEUI_ICU_CHECK_ONLY)
    foreach(_module IN LISTS _oneui_text_modules)
        if(NOT EXISTS "${ONEUI_BUNDLED_SKIA_OUT}/${_module}.lib" AND NOT EXISTS "${ONEUI_BUNDLED_SKIA_OUT}/lib${_module}.a")
            message(FATAL_ERROR "Required Skia text module ${_module} missing. Rebuild the pinned Skia with skparagraph and skunicode_icu targets.")
        endif()
    endforeach()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/OneUIIcuData.cmake")
option(ONEUI_LAZY_EMBEDDED_FONTS "Create embedded variable-font weight instances on first use" ON)
add_library(oneui_text STATIC src/text/text_layout.cpp src/text/font_manager.cpp
    src/text/embedded_fonts.cpp src/text/embedded_font_provider.cpp src/text/font_catalog.cpp src/text/canvas_text.cpp src/text/glyph_metrics.cpp)
target_compile_definitions(oneui_text PRIVATE ONEUI_LAZY_EMBEDDED_FONTS=$<BOOL:${ONEUI_LAZY_EMBEDDED_FONTS}>)
set_property(SOURCE src/text/embedded_font_provider.cpp APPEND PROPERTY COMPILE_OPTIONS
    "$<$<CXX_COMPILER_ID:MSVC>:/GR->" "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fno-rtti>")
set_target_properties(oneui_text PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(oneui_text PRIVATE include src)
target_link_libraries(oneui_text PUBLIC oneui_skia)
target_compile_definitions(oneui_text PRIVATE ONEUI_BUILDING_DLL)
if(ONEUI_SKIA_MODE STREQUAL "bundled-static")
    target_include_directories(oneui_text PRIVATE "${ONEUI_BUNDLED_SKIA_ROOT}/third_party/externals/icu/source/common")
    target_compile_definitions(oneui_text PRIVATE U_STATIC_IMPLEMENTATION U_DISABLE_RENAMING=1)
    if(WIN32)
        # The pinned Skia strike headers require C++20. Keep it confined to this source.
        set_property(SOURCE src/text/glyph_metrics.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS ONEUI_WIN32_GLYPH_MASK_WARMUP)
        if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
            set_property(SOURCE src/text/glyph_metrics.cpp APPEND PROPERTY COMPILE_OPTIONS /std:c++20)
        else()
            set_property(SOURCE src/text/glyph_metrics.cpp APPEND PROPERTY COMPILE_OPTIONS -std=c++20)
        endif()
        if(ONEUI_WINDOWS_BASELINE STREQUAL "win7")
            set(ONEUI_SKIA_ROOT "${ONEUI_BUNDLED_SKIA_ROOT}")
            set(ONEUI_SKIA_CHECK_ONLY ON)
            include("${CMAKE_CURRENT_LIST_DIR}/../scripts/apply-skia-win7-patches.cmake")
            unset(ONEUI_SKIA_CHECK_ONLY)
            target_compile_definitions(oneui_text PRIVATE ONEUI_PORTABLE_FONT_LOADER=1)
        endif()
    endif()
    if(WIN32 OR APPLE)
        set(_oneui_icu_data "${ONEUI_BUNDLED_SKIA_ROOT}/third_party/externals/icu/common/icudtl.dat")
        oneui_prepare_icu_data("${_oneui_icu_data}" _oneui_icu_data)
        set(_oneui_icu_source "${CMAKE_CURRENT_BINARY_DIR}/generated/icu_data.cpp")
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        add_custom_command(OUTPUT "${_oneui_icu_source}"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed-compressed-binary.py"
                --input "${_oneui_icu_data}"
                --output "${_oneui_icu_source}"
                --symbol oneuiEmbeddedIcuData
                --icu-filter skunicode-text
            DEPENDS "${_oneui_icu_data}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed-compressed-binary.py" VERBATIM)
        target_sources(oneui_text PRIVATE src/text/icu_data_win32.cpp "${_oneui_icu_source}")
        # Data-only arrays need no IPO IR. MSVC /GL otherwise expands each
        # literal byte into a large intermediate object without runtime gain.
        set_property(SOURCE "${_oneui_icu_source}" APPEND PROPERTY COMPILE_OPTIONS
            "$<$<CXX_COMPILER_ID:MSVC>:/GL->")
        target_compile_definitions(oneui_text PRIVATE ONEUI_EMBEDDED_ICU=1)
        target_include_directories(oneui_text PRIVATE "${ONEUI_BUNDLED_SKIA_ROOT}/third_party/externals/zlib")
        if(WIN32)
            target_link_libraries(oneui_text PUBLIC bcrypt)
        endif()
    endif()
endif()
if(WIN32)
    target_link_libraries(oneui_text PUBLIC dwrite gdi32 user32 ole32 oleaut32 uuid windowscodecs fontsub usp10 advapi32)
    target_compile_definitions(oneui_text PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(APPLE)
    target_compile_definitions(oneui_text PRIVATE ONEUI_PORTABLE_FONT_LOADER=1)
    if(ONEUI_SKIA_MODE STREQUAL "bundled-static")
        # The pinned Apple Skia archive omits RTTI. Our lazy font provider
        # subclasses TypefaceFontProvider and must use the same RTTI setting.
        set_property(SOURCE src/text/font_manager.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-rtti)
    endif()
    target_link_libraries(oneui_text PUBLIC "-framework CoreText" "-framework CoreGraphics" "-framework CoreFoundation")
elseif(ANDROID)
    # Skia's Android font manager reads system font configuration with FreeType.
    # ICU data is embedded in the pinned Android archive; no desktop fontconfig.
    target_link_libraries(oneui_text PUBLIC log)
elseif(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    target_compile_definitions(oneui_text PRIVATE ONEUI_FONTMGR_DIRECTORY=1)
    # The directory fallback derives from SkFontMgr, which the pinned GN
    # build compiles without C++ RTTI.
    set_property(SOURCE src/text/font_manager.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-rtti)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(ONEUI_TEXT_FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
    if(ONEUI_SKIA_MODE STREQUAL "bundled-static")
        # The pinned Linux Skia archive omits RTTI; match its setting for
        # translation units subclassing or instantiating TypefaceFontProvider.
        set_property(SOURCE src/text/font_manager.cpp src/text/text_layout.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-rtti)
    endif()
    target_link_libraries(oneui_text PUBLIC PkgConfig::ONEUI_TEXT_FONTCONFIG)
endif()
