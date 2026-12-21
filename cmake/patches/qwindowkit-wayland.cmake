# Builds QWindowKit against Qt packages compiled without Wayland support (some
# Linux distributions): the Wayland window context is only compiled when Qt
# has it; X11 and the generic Qt context are used otherwise. No effect on
# Windows or macOS.
set(_guard "defined(QT_FEATURE_wayland) && QT_FEATURE_wayland == 1")

foreach(_f "src/core/contexts/linuxwaylandcontext.cpp" "src/core/contexts/linuxwaylandcontext_p.h")
    file(READ "${_f}" _s)
    if(NOT _s MATCHES "QT_FEATURE_wayland")
        file(WRITE "${_f}" "#include <QtGui/qtguiglobal.h>\n#if ${_guard}\n${_s}\n#endif\n")
    endif()
endforeach()

set(_f "src/core/windowagentbase.cpp")
file(READ "${_f}" _s)
if(NOT _s MATCHES "QT_FEATURE_wayland")
    string(REPLACE "#  include \"linuxwaylandcontext_p.h\""
                   "#  if ${_guard}\n#    include \"linuxwaylandcontext_p.h\"\n#  endif" _s "${_s}")
    string(REPLACE "        if (Private::isWaylandPlatform() && Private::waylandAPI().isValid()) {\n            return new LinuxWaylandContext();\n        }"
                   "#    if ${_guard}\n        if (Private::isWaylandPlatform() && Private::waylandAPI().isValid()) {\n            return new LinuxWaylandContext();\n        }\n#    endif" _s "${_s}")
    file(WRITE "${_f}" "${_s}")
endif()
