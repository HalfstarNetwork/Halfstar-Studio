# Téléchargement automatique de Qt (binaires officiels précompilés) via aqtinstall.
#
# Sous Windows, rien à installer à la main : CMake télécharge aqt.exe (outil autonome,
# sans Python) puis récupère Qt dans <source>/external/qt. Le téléchargement n'a lieu
# qu'une seule fois, les builds suivants réutilisent le dossier.
#
# Pour utiliser un Qt déjà installé : -DHALFSTAR_DOWNLOAD_QT=OFF -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64

set(HALFSTAR_QT_VERSION "6.8.3" CACHE STRING "Version de Qt à télécharger")
set(HALFSTAR_AQT_VERSION "3.3.0" CACHE STRING "Version de aqtinstall")
set(HALFSTAR_QT_DIR "${CMAKE_SOURCE_DIR}/external/qt" CACHE PATH "Dossier où Qt est téléchargé")

if(WIN32)
    set(_default_download ON)
else()
    set(_default_download OFF) # Linux/macOS : Qt du système (paquets qt6-base-dev, brew...)
endif()
option(HALFSTAR_DOWNLOAD_QT "Télécharger Qt automatiquement" ${_default_download})

if(NOT HALFSTAR_DOWNLOAD_QT)
    return()
endif()

if(NOT WIN32)
    message(WARNING "Le téléchargement auto de Qt n'est prévu que sous Windows. Utilisation du Qt du système.")
    return()
endif()

if(MSVC)
    set(_qt_arch "win64_msvc2022_64")
    set(_qt_subdir "msvc2022_64")
elseif(MINGW)
    set(_qt_arch "win64_mingw")
    set(_qt_subdir "mingw_64")
else()
    message(FATAL_ERROR "Compilateur Windows non supporté (utilise MSVC ou MinGW).")
endif()

set(_qt_prefix "${HALFSTAR_QT_DIR}/${HALFSTAR_QT_VERSION}/${_qt_subdir}")

if(NOT EXISTS "${_qt_prefix}/lib/cmake/Qt6/Qt6Config.cmake")
    set(_aqt "${HALFSTAR_QT_DIR}/aqt-${HALFSTAR_AQT_VERSION}.exe")
    if(NOT EXISTS "${_aqt}")
        message(STATUS "[Halfstar] Téléchargement de aqtinstall ${HALFSTAR_AQT_VERSION}...")
        file(DOWNLOAD
            "https://github.com/miurahr/aqtinstall/releases/download/v${HALFSTAR_AQT_VERSION}/aqt.exe"
            "${_aqt}.part"
            SHOW_PROGRESS STATUS _st TLS_VERIFY ON)
        list(GET _st 0 _code)
        if(NOT _code EQUAL 0)
            file(REMOVE "${_aqt}.part")
            message(FATAL_ERROR "Impossible de télécharger aqt.exe : ${_st}")
        endif()
        file(RENAME "${_aqt}.part" "${_aqt}")
    endif()

    message(STATUS "[Halfstar] Téléchargement de Qt ${HALFSTAR_QT_VERSION} (${_qt_arch}) — quelques minutes, une seule fois...")
    execute_process(
        COMMAND "${_aqt}" install-qt windows desktop ${HALFSTAR_QT_VERSION} ${_qt_arch}
                --outputdir "${HALFSTAR_QT_DIR}"
        RESULT_VARIABLE _res)
    if(NOT _res EQUAL 0 OR NOT EXISTS "${_qt_prefix}/lib/cmake/Qt6/Qt6Config.cmake")
        message(FATAL_ERROR "Échec du téléchargement de Qt (code ${_res}). Vérifie ta connexion et relance CMake.")
    endif()
endif()

message(STATUS "[Halfstar] Qt utilisé : ${_qt_prefix}")
list(PREPEND CMAKE_PREFIX_PATH "${_qt_prefix}")
set(HALFSTAR_QT_BIN_DIR "${_qt_prefix}/bin" CACHE INTERNAL "")
