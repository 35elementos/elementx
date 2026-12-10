cmake_minimum_required(VERSION 3.16)
project(elementx_preview C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
FetchContent_Declare(ArduinoJson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2 GIT_SHALLOW TRUE)
FetchContent_GetProperties(ArduinoJson)
if(NOT arduinojson_POPULATED)
  FetchContent_Populate(ArduinoJson)
endif()

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SDK ${ROOT}/freeink-sdk/libs)

file(GLOB LIB_DIRS ${ROOT}/lib/*)
set(INCS ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${ROOT}/src ${ROOT}/lib ${ROOT}/lib/hal ${ROOT}/lib/uzlib/src)
foreach(d ${LIB_DIRS})
  list(APPEND INCS ${d})
endforeach()
file(GLOB SDK_INCS ${SDK}/*/*/include ${ROOT}/lib/*/include ${ROOT}/lib/*/src)
list(APPEND INCS ${SDK_INCS} ${ROOT}/src/activities/library ${ROOT}/src/activities/reader ${ROOT}/src/activities/settings)

# I18n sources are generated from the YAML translations (as platformio does pre-build).
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen_i18n)
file(MAKE_DIRECTORY ${GEN})
file(GLOB TRANSLATIONS ${ROOT}/lib/I18n/translations/*.yaml)
add_custom_command(OUTPUT ${GEN}/I18nKeys.h ${GEN}/I18nStrings.h ${GEN}/I18nStrings.cpp
  COMMAND python3 ${ROOT}/scripts/gen_i18n.py ${ROOT}/lib/I18n/translations ${GEN}
  DEPENDS ${TRANSLATIONS} ${ROOT}/scripts/gen_i18n.py)
list(APPEND INCS ${GEN} ${arduinojson_SOURCE_DIR}/src)

set(SRCS
  ${GEN}/I18nStrings.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/host_impl.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/screens.cpp
  ${ROOT}/lib/GfxRenderer/GfxRenderer.cpp
  ${ROOT}/lib/GfxRenderer/Bitmap.cpp
  ${ROOT}/lib/GfxRenderer/BitmapHelpers.cpp
  ${ROOT}/lib/GfxRenderer/FontCacheManager.cpp
  ${ROOT}/lib/EpdFont/EpdFont.cpp
  ${ROOT}/lib/EpdFont/EpdFontFamily.cpp
  ${ROOT}/lib/EpdFont/FontDecompressor.cpp
  ${ROOT}/lib/EpdFont/SdCardFont.cpp
  ${ROOT}/lib/EpdFont/TtfEpdFont.cpp
  ${ROOT}/lib/Utf8/Utf8.cpp
  ${ROOT}/lib/MiniBidi/BidiUtils.cpp
  ${ROOT}/lib/Memory/BuildScratch.cpp
  ${ROOT}/lib/I18n/I18n.cpp
  ${ROOT}/lib/uzlib/src/tinflate.c
  ${ROOT}/lib/InflateReader/InflateReader.cpp
  ${ROOT}/lib/FsHelpers/FsHelpers.cpp
  ${ROOT}/lib/MiniBidi/minibidi.c
  ${ROOT}/src/CrossPointSettings.cpp
  ${ROOT}/src/RecentBooksStore.cpp
  ${ROOT}/src/activities/UiListActivity.cpp
  ${ROOT}/src/util/ButtonNavigator.cpp
  ${ROOT}/lib/LibraryIndex/LibraryIndexFile.cpp
  ${ROOT}/lib/LibraryIndex/LibraryFormat.cpp
  ${ROOT}/lib/LibraryIndex/LibraryText.cpp
  ${ROOT}/src/MappedInputManager.cpp
  ${ROOT}/src/activities/reader/ReaderToolbarUi.cpp
  ${ROOT}/src/activities/reader/ReaderSheets.cpp
  ${ROOT}/src/SettingsList.cpp
  ${ROOT}/lib/EpdFont/SdCardFontRegistry.cpp
  ${ROOT}/lib/KOReaderSync/KOReaderCredentialStore.cpp
  ${ROOT}/src/ReaderFontSizes.cpp
  ${ROOT}/lib/Serialization/PersistableStore.cpp
  ${SDK}/font/FreeInkFont/src/FontAlloc.c
  ${ROOT}/src/components/UITheme.cpp
  ${ROOT}/src/components/CoverGridHomeUi.cpp
  ${ROOT}/src/components/elementx/ExUi.cpp
  ${ROOT}/src/components/elementx/ExIcons.cpp
  ${ROOT}/src/components/elementx/ExFonts.cpp
  ${ROOT}/src/components/elementx/ExFontChips.cpp
  ${ROOT}/src/components/elementx/ExPage.cpp
  ${ROOT}/src/components/elementx/ExWallpaper.cpp
  ${ROOT}/src/activities/elementx/ExPages.cpp
  ${ROOT}/src/components/UiAppHost.cpp
  ${ROOT}/src/components/themes/BaseTheme.cpp
  ${ROOT}/src/components/themes/lyra/LyraTheme.cpp
  ${ROOT}/src/components/themes/lyra/Lyra3CoversTheme.cpp
  ${ROOT}/src/components/themes/roundedraff/RoundedRaffTheme.cpp
  ${SDK}/ui/FreeInkUI/src/FreeInkUI.cpp
)
# Real activity drawing code, extracted verbatim at build time (see extract_methods.py).
set(XDIR ${CMAKE_CURRENT_BINARY_DIR}/extracted)
file(MAKE_DIRECTORY ${XDIR})
set(XSRCS)
function(extract_activity SRC CLS KEEP)
  get_filename_component(base ${SRC} NAME_WE)
  set(outf ${XDIR}/${base}.cpp)
  add_custom_command(OUTPUT ${outf}
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/extract_methods.py ${ROOT}/${SRC} ${outf} ${CLS} ${KEEP}
    DEPENDS ${ROOT}/${SRC} ${CMAKE_CURRENT_SOURCE_DIR}/extract_methods.py)
  set(XSRCS ${XSRCS} ${outf} PARENT_SCOPE)
endfunction()
extract_activity(src/activities/library/LibraryGridActivity.cpp LibraryGridActivity render,drawCard)

add_executable(preview ${XSRCS} ${SRCS})
target_include_directories(preview PRIVATE ${INCS})
target_compile_definitions(preview PRIVATE ELEMENTX_HOST_PREVIEW=1 FREEINK_DEVICE_X4PRO=1 CROSSPOINT_VERSION="2.0.0-x4pro")
target_compile_options(preview PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-include>;$<$<COMPILE_LANGUAGE:CXX>:Arduino.h>;-w;-O1)
