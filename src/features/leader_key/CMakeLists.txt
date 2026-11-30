# leader_key: a leader key after Leader Key for macOS. One hotkey opens an overlay of keys; a key
# runs an action or opens a nested group. The config is Leader Key's JSON (leader.json in the
# config home). The overlay is shell QML on the LeaderKey singleton. The composition root
# (src/app/waku/leader_glue.h) gives it the config home and the app catalogue. See design.md.
waku_feature(NAME leader_key
  SOURCES
    leader_actions.cpp
    leader_actions.h
    leader_config.cpp
    leader_config.h
    leader_navigator.cpp
    leader_navigator.h
    leader_system.h
  WIN32_SOURCES
    win32/leader_system_win.cpp
  QML_SOURCES
    qml/leader_key_service.cpp
    qml/leader_key_service.h
  TESTS
    tests/test_leader_actions.cpp
    tests/test_leader_config.cpp
    tests/test_leader_key_service.cpp
    tests/test_leader_navigator.cpp
  SYSTEM_LIBS
    shell32
    user32)
# Fakes (testing/leader_fakes.h) are header-only and included by the tests only.
