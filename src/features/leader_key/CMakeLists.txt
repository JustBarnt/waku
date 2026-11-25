# leader_key: a leader key after Leader Key for macOS. One hotkey opens an overlay of keys; a key
# runs an action or opens a nested group. The config is Leader Key's JSON (leader.json in the
# config home). This step has the pure part: the config parser and the navigator. See design.md.
waku_feature(NAME leader_key
  SOURCES
    leader_config.cpp
    leader_config.h
    leader_navigator.cpp
    leader_navigator.h
  TESTS
    tests/test_leader_config.cpp
    tests/test_leader_navigator.cpp)
