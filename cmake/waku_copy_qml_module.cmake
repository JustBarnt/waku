# Copies the build-directory copy of one QML module to a deploy folder. Run by the deploy target
# (cmake/waku_deploy.cmake) at build time, because the .qml files reach the module's output folder
# only when the module is built:
#
#   cmake -DFROM=<QT_QML_MODULE_OUTPUT_DIRECTORY> -DTO=<dist>/modules/<URI as path> -P <this file>
#
# Copies qmldir, *.qmltypes and *.qml from FROM, not its subfolders (a child module such as
# Quickshell/Io is a module of its own) and never the *plugin.lib or *_qml_module_dir_map.qrc next
# to them. Files of those kinds in TO that FROM no longer has are deleted, so a removed .qml does
# not linger in dist.
if(NOT FROM OR NOT TO)
  message(FATAL_ERROR "waku_copy_qml_module: pass -DFROM=<module output folder> -DTO=<folder>")
endif()
if(NOT EXISTS "${FROM}/qmldir")
  message(FATAL_ERROR "waku_copy_qml_module: ${FROM} has no qmldir; build the module first")
endif()

file(MAKE_DIRECTORY "${TO}")
file(GLOB _sources LIST_DIRECTORIES false "${FROM}/qmldir" "${FROM}/*.qmltypes" "${FROM}/*.qml")
file(GLOB _existing LIST_DIRECTORIES false "${TO}/qmldir" "${TO}/*.qmltypes" "${TO}/*.qml")

set(_names "")
foreach(_source IN LISTS _sources)
  cmake_path(GET _source FILENAME _name)
  list(APPEND _names "${_name}")
  file(COPY_FILE "${_source}" "${TO}/${_name}" ONLY_IF_DIFFERENT)
endforeach()

foreach(_old IN LISTS _existing)
  cmake_path(GET _old FILENAME _name)
  if(NOT _name IN_LIST _names)
    file(REMOVE "${_old}")
  endif()
endforeach()
