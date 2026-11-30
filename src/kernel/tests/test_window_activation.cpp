// The testable edges of window activation: a null window is ignored and nothing is touched. No
// test raises a real window.
#include <gtest/gtest.h>

#include "kernel/win32/window_activation.h"

using namespace waku::kernel;

TEST(KernelWindowActivation, ANullWindowIsNotRaised) { EXPECT_FALSE(raiseWindow(0)); }

TEST(KernelWindowActivation, ANullWindowHasNoProcessName) {
  EXPECT_TRUE(processNameOfWindow(0).isEmpty());
}
