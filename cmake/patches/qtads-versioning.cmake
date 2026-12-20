# Patch applied to Qt Advanced Docking System after download.
# Its Versioning.cmake runs `git describe` in the *top-level* source directory,
# which yields our own repository's tags instead of ADS's. On Windows this leaves
# the DLL version resource empty and breaks the build (RC2127). We make it use
# ADS_VERSION when it is defined. The script is idempotent.
set(_file "${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules/Versioning.cmake")
file(READ "${_file}" _content)
string(FIND "${_content}" "HALFSTAR_PATCHED" _already)
if(_already EQUAL -1)
    string(REPLACE
        "# Remove leading \"v\" if present"
        "# HALFSTAR_PATCHED: prefer the explicit version when given\nif(ADS_VERSION)\n    set(GIT_DESC_RAW \"\${ADS_VERSION}\")\nendif()\n\n# Remove leading \"v\" if present"
        _content "${_content}")
    file(WRITE "${_file}" "${_content}")
endif()
