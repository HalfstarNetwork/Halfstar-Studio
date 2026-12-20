# Automatic Qt download (official prebuilt binaries) through aqtinstall.
#
# On Windows nothing has to be installed by hand: CMake downloads aqt.exe (a
# standalone tool, no Python needed) and fetches Qt into <source>/external/qt.
# This happens only once; later builds reuse the folder.
#
# To use an existing Qt install: -DHALFSTAR_DOWNLOAD_QT=OFF -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64

set(HALFSTAR_QT_VERSION "6.8.3" CACHE STRING "Qt version to download")
set(HALFSTAR_AQT_VERSION "3.3.0" CACHE STRING "aqtinstall version")
set(HALFSTAR_QT_DIR "${CMAKE_SOURCE_DIR}/external/qt" CACHE PATH "Folder where Qt is downloaded")

if(WIN32)
    set(_default_download ON)
else()
    set(_default_download OFF) # Linux/macOS: system Qt (qt6-base-dev packages, brew...)
endif()
option(HALFSTAR_DOWNLOAD_QT "Download Qt automatically" ${_default_download})

if(NOT HALFSTAR_DOWNLOAD_QT)
    return()
endif()

if(NOT WIN32)
    message(WARNING "Automatic Qt download is only supported on Windows. Using the system Qt.")
    return()
endif()

if(MSVC)
    set(_qt_arch "win64_msvc2022_64")
    set(_qt_subdir "msvc2022_64")
elseif(MINGW)
    set(_qt_arch "win64_mingw")
    set(_qt_subdir "mingw_64")
else()
    message(FATAL_ERROR "Unsupported Windows compiler (use MSVC or MinGW).")
endif()

set(_qt_prefix "${HALFSTAR_QT_DIR}/${HALFSTAR_QT_VERSION}/${_qt_subdir}")

if(NOT EXISTS "${_qt_prefix}/lib/cmake/Qt6/Qt6Config.cmake")
    set(_aqt "${HALFSTAR_QT_DIR}/aqt-${HALFSTAR_AQT_VERSION}.exe")
    if(NOT EXISTS "${_aqt}")
        message(STATUS "[Halfstar] Downloading aqtinstall ${HALFSTAR_AQT_VERSION}...")
        file(DOWNLOAD
            "https://github.com/miurahr/aqtinstall/releases/download/v${HALFSTAR_AQT_VERSION}/aqt.exe"
            "${_aqt}.part"
            SHOW_PROGRESS STATUS _st TLS_VERIFY ON)
        list(GET _st 0 _code)
        if(NOT _code EQUAL 0)
            file(REMOVE "${_aqt}.part")
            message(FATAL_ERROR "Could not download aqt.exe: ${_st}")
        endif()
        file(RENAME "${_aqt}.part" "${_aqt}")
    endif()

    message(STATUS "[Halfstar] Downloading Qt ${HALFSTAR_QT_VERSION} (${_qt_arch}) — a few minutes, only once...")
    execute_process(
        COMMAND "${_aqt}" install-qt windows desktop ${HALFSTAR_QT_VERSION} ${_qt_arch}
                --outputdir "${HALFSTAR_QT_DIR}"
        RESULT_VARIABLE _res)
    if(NOT _res EQUAL 0 OR NOT EXISTS "${_qt_prefix}/lib/cmake/Qt6/Qt6Config.cmake")
        message(FATAL_ERROR "Qt download failed (code ${_res}). Check your connection and run CMake again.")
    endif()
endif()

message(STATUS "[Halfstar] Using Qt from ${_qt_prefix}")
list(PREPEND CMAKE_PREFIX_PATH "${_qt_prefix}")
set(HALFSTAR_QT_BIN_DIR "${_qt_prefix}/bin" CACHE INTERNAL "")
