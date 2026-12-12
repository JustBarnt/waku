# deploy: assembles a portable folder, dist/waku by default (WAKU_DIST_DIR):
#
#   waku.exe, wakuc.exe, wakukeys.exe                   the bar, its console client and the hotkey
#                                                       daemon
#   <Qt runtime>                                        windeployqt, scanning src/ and cmake/deploy_imports/
#   modules/waku/, modules/waku/widgets/,               every QML module of src/ as a read-only
#   modules/waku/services/, modules/Quickshell/ ...     reference: .qml, qmldir and .qmltypes of
#                                                       waku, waku.widgets, waku.services and the
#                                                       Quickshell modules (import path root:
#                                                       modules/)
#   examples/config/                                    the sample config home
#
# The modules stay compiled into waku.exe; modules/ is only for reading, for copying a widget into
# a config home's widgets/ folder, and for qmllint/qmlls (pass -I <dist>/waku/modules), so a shell's
# `import waku...` and `import Quickshell...` resolve in the editor.
#
#   cmake --build --preset <preset> --target deploy
#
# Nothing here writes outside WAKU_DIST_DIR.
set(WAKU_DIST_DIR "${PROJECT_SOURCE_DIR}/dist/waku" CACHE PATH "deploy output folder")
set(_dist "${WAKU_DIST_DIR}")
set(_modules "${_dist}/modules")

# Image formats: windeployqt takes every imageformats plugin it finds (qgif, qico, qjpeg, qsvg and,
# from the Qt Image Formats add-on, qwebp). Shells load .webp wallpapers, so qwebp is required; the
# add-on's other formats (qicns, qtga, qtiff, qwbmp) stay out.
set(_windeployqt_flags $<IF:$<CONFIG:Debug>,--debug,--release>
  --no-translations --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw
  --include-plugins qwebp --exclude-plugins qicns,qtga,qtiff,qwbmp)
if(NOT EXISTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/imageformats/qwebp.dll")
  message(WARNING "The qwebp image plugin is missing from Qt (${QT6_INSTALL_PREFIX}): install the "
                  "Qt Image Formats module (qtimageformats), or .webp images will not load.")
endif()

# QML modules: every target in WAKU_QML_MODULE_TARGETS (waku, waku.widgets, waku.services and the
# Quickshell modules; each adds itself where it is made). The build-directory copy of each module
# (qmldir, .qmltypes, the .qml files) goes to modules/<URI as path>. The copy runs at build time,
# because the .qml files reach the module's output folder only when the module is built.
get_property(_qml_module_targets GLOBAL PROPERTY WAKU_QML_MODULE_TARGETS)
set(_module_commands "")
foreach(_target IN LISTS _qml_module_targets)
  get_target_property(_out ${_target} QT_QML_MODULE_OUTPUT_DIRECTORY)
  get_target_property(_uri ${_target} QT_QML_MODULE_URI)
  string(REPLACE "." "/" _uri_path "${_uri}")
  list(APPEND _module_commands
    COMMAND ${CMAKE_COMMAND} -DFROM=${_out} -DTO=${_modules}/${_uri_path}
            -P "${PROJECT_SOURCE_DIR}/cmake/waku_copy_qml_module.cmake")
endforeach()

add_custom_target(deploy
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_dist}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          $<TARGET_FILE:waku> $<TARGET_FILE:wakuc> $<TARGET_FILE:wakukeys> "${_dist}"
  COMMAND Qt6::windeployqt ${_windeployqt_flags} --dir "${_dist}"
          --qmldir "${PROJECT_SOURCE_DIR}/src"
          --qmldir "${PROJECT_SOURCE_DIR}/cmake/deploy_imports" "${_dist}/$<TARGET_FILE_NAME:waku>"
  ${_module_commands}
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/examples/config"
          "${_dist}/examples/config"
  DEPENDS waku wakuc wakukeys
  COMMENT "Deploying to ${_dist}"
  VERBATIM)
