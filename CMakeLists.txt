cmake_minimum_required(VERSION 3.24)
# major.minor.patch.tweak: small fixes bump the fourth number (0.2.0 â†’ 0.2.0.1).
project(Pierr VERSION 0.4.0.1 LANGUAGES CXX)
if(NOT PROJECT_VERSION_TWEAK)
    set(PROJECT_VERSION_TWEAK 0)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Quick Qml OpenGL Xml Concurrent Svg Test)
qt_standard_project_setup(REQUIRES 6.8)

# QCoro: C++20 coroutines over Qt (co_await on network replies, futures, timers).
include(FetchContent)
set(QCORO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(QCORO_WITH_QTDBUS OFF CACHE BOOL "" FORCE)
set(QCORO_WITH_QTWEBSOCKETS OFF CACHE BOOL "" FORCE)
set(QCORO_WITH_QTQUICK OFF CACHE BOOL "" FORCE)
set(QCORO_WITH_QTTEST OFF CACHE BOOL "" FORCE)
set(QCORO_WITH_QML OFF CACHE BOOL "" FORCE)
set(QCORO_WITH_QTDESIGNER OFF CACHE BOOL "" FORCE)
FetchContent_Declare(qcoro GIT_REPOSITORY https://github.com/qcoro/qcoro.git GIT_TAG v0.13.0 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(qcoro)

# libmpv from scripts/fetch-deps.ps1.
set(MPV_DIR ${CMAKE_SOURCE_DIR}/deps/mpv)
add_library(mpv SHARED IMPORTED)
set_target_properties(mpv PROPERTIES
    IMPORTED_IMPLIB ${MPV_DIR}/mpv.lib
    IMPORTED_LOCATION ${MPV_DIR}/libmpv-2.dll
    INTERFACE_INCLUDE_DIRECTORIES ${MPV_DIR}/include)

# libarchive (with zlib and liblzma), static, from scripts/build-archive.ps1: the comic reader's
# CBZ, CBR and CB7.
set(ARCHIVE_DIR ${CMAKE_SOURCE_DIR}/deps/archive)
add_library(libarchive STATIC IMPORTED)
set_target_properties(libarchive PROPERTIES
    IMPORTED_LOCATION ${ARCHIVE_DIR}/lib/archive.lib
    INTERFACE_INCLUDE_DIRECTORIES ${ARCHIVE_DIR}/include
    INTERFACE_COMPILE_DEFINITIONS LIBARCHIVE_STATIC
    INTERFACE_LINK_LIBRARIES "${ARCHIVE_DIR}/lib/lzma.lib;${ARCHIVE_DIR}/lib/zs.lib;bcrypt;advapi32")

file(GLOB_RECURSE PIERR_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
qt_add_executable(pierr WIN32 ${PIERR_SOURCES} resources/pierr.rc)

file(GLOB PIERR_QML CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} qml/*.qml qml/*/*.qml)
file(GLOB PIERR_ICONS CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} icons/*.svg)
file(GLOB_RECURSE PIERR_STRINGS CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} strings/*.xml)
set_source_files_properties(qml/Theme.qml qml/Nav.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
# Imported by Main.qml only, not a type of the module.
set_source_files_properties(qml/BenchRun.js qml/TourRun.js PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
qt_add_qml_module(pierr
    URI Pierr
    VERSION 1.0
    QML_FILES ${PIERR_QML} qml/BenchRun.js qml/TourRun.js
    RESOURCES fonts/inter.ttf resources/icon.png ${PIERR_ICONS} ${PIERR_STRINGS}
)

# The generated QML type registrations include the headers by name.
file(GLOB PIERR_SOURCE_DIRS LIST_DIRECTORIES true ${CMAKE_SOURCE_DIR}/src/*)
list(FILTER PIERR_SOURCE_DIRS EXCLUDE REGEX "\\.(cpp|h)$")
target_include_directories(pierr PRIVATE src ${PIERR_SOURCE_DIRS})
target_compile_definitions(pierr PRIVATE QT_NO_KEYWORDS PIERR_VERSION="${PROJECT_VERSION}"
    PIERR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} PIERR_VERSION_MINOR=${PROJECT_VERSION_MINOR} PIERR_VERSION_PATCH=${PROJECT_VERSION_PATCH} PIERR_VERSION_TWEAK=${PROJECT_VERSION_TWEAK})
target_compile_options(pierr PRIVATE /utf-8 /bigobj)
target_link_libraries(pierr PRIVATE
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Quick Qt6::Qml Qt6::OpenGL Qt6::Xml Qt6::Concurrent Qt6::Svg
    QCoro6::Core QCoro6::Network
    mpv libarchive dwmapi psapi iphlpapi ws2_32 ole32 opengl32 delayimp windowsapp)
# libmpv (116 MB) loads when the player first opens, not at startup.
target_link_options(pierr PRIVATE /DELAYLOAD:libmpv-2.dll)

# Unit tests (scripts\test.ps1): one program per tests/*Test.cpp, with the sources it needs.
enable_testing()
function(pierr_test name)
    qt_add_executable(${name} tests/${name}.cpp ${ARGN})
    target_include_directories(${name} PRIVATE src ${PIERR_SOURCE_DIRS})
    target_compile_options(${name} PRIVATE /utf-8)
    target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Qml Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()
pierr_test(WatchedBitfieldTest src/stremio/WatchedBitfield.cpp)
pierr_test(HandoffTest src/stremio/Handoff.cpp)
pierr_test(DevicesTest src/stremio/Devices.cpp src/stremio/Handoff.cpp)
pierr_test(SubtitleTest src/cast/SubtitleFile.cpp src/player/IntroLearner.cpp)
pierr_test(ComicArchiveTest src/comics/ComicArchive.cpp)
target_link_libraries(ComicArchiveTest PRIVATE libarchive)
target_compile_definitions(ComicArchiveTest PRIVATE PIERR_TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data")
pierr_test(ComicScanTest src/comics/ComicScan.cpp src/comics/ComicScan.h src/comics/ComicArchive.cpp)
target_link_libraries(ComicScanTest PRIVATE libarchive)
pierr_test(OpdsTest src/comics/Opds.cpp src/comics/ComicArchive.cpp)
target_link_libraries(OpdsTest PRIVATE libarchive)
pierr_test(ExtensionStoresTest src/comics/ExtensionStores.cpp)
pierr_test(PieceRangesTest src/torrent/PieceRanges.cpp)
pierr_test(PartialDownloadTest src/downloads/PartialDownload.cpp)
pierr_test(DroppedTest src/app/Dropped.cpp)
pierr_test(ChromecastTest src/cast/Chromecast.cpp src/cast/Chromecast.h)
target_link_libraries(ChromecastTest PRIVATE Qt6::Network QCoro6::Core QCoro6::Network)
pierr_test(TrackerScrapeTest src/torrent/TrackerScrape.cpp)
target_link_libraries(TrackerScrapeTest PRIVATE Qt6::Network QCoro6::Core QCoro6::Network)
pierr_test(TrackerListTest src/torrent/TrackerList.cpp)
target_link_libraries(TrackerListTest PRIVATE QCoro6::Core)
pierr_test(StreamFallbackTest src/stremio/StreamFallback.cpp)
target_link_libraries(StreamFallbackTest PRIVATE QCoro6::Core)
