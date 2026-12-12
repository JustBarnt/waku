# waku's product code by intent (docs/architecture.md).
# Include root is src/ (#include "features/tray/tray_host.h"); waku_kernel carries it.
#
# Order: kernel, control, host, ui, features, quickshell, app, then the QML modules. Features link
# the kernel, control and host; quickshell (the Quickshell compatibility modules) builds on host and
# the features. Every unit that contributes to the aggregated QML modules or to the test binary
# (waku_feature(), waku_contribute()) runs before modules/qml_modules.cmake, which reads the
# contributions; app contributes SafeShell.qml and DefaultShell.qml. The modules are included from here and not added
# as a subdirectory: see src/modules/qml_modules.cmake for why.
#
# Every QML module of src/ writes its build-directory copy (qmldir, .qmltypes, the .qml files) to
# <build>/qml_modules/<URI as path>: waku -> qml_modules/waku, waku.services ->
# qml_modules/waku/services, Quickshell.Io -> qml_modules/Quickshell/Io. qt_add_qml_module derives
# that folder from QT_QML_OUTPUT_DIRECTORY when a module names no OUTPUT_DIRECTORY, and passes the
# common root to qmlcachegen and qmllint as an import path, so both resolve `import waku`,
# `import waku.services` and `import Quickshell...` across modules. The folder is only for the
# tools and for deploy (cmake/waku_deploy.cmake reads each module's output folder from its target):
# at run time the modules come from the static plugins and resources (qrc:/qt/qml/<URI>), and
# qml_modules is on no engine import path. It is not <build>/qml, which windeployqt fills with
# Qt's own modules for the executables in the build tree. The folder is created here because Qt adds
# QT_QML_OUTPUT_DIRECTORY to the import path only when it exists at configure time.
set(QT_QML_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/qml_modules)
file(MAKE_DIRECTORY ${QT_QML_OUTPUT_DIRECTORY})
foreach(unit IN ITEMS kernel control host ui features quickshell app)
  add_subdirectory(${unit})
endforeach()
include(modules/qml_modules.cmake)  # waku.services, waku.widgets
# Every QML module target adds itself to WAKU_QML_MODULE_TARGETS where it is made, and
# cmake/waku_deploy.cmake copies each to dist/waku/modules. These two are made in
# modules/qml_modules.cmake, which stays untouched, so they are added here.
set_property(GLOBAL APPEND PROPERTY WAKU_QML_MODULE_TARGETS waku_services waku_widgets)
