#include <gtest/gtest.h>

#include "kernel/qt/process_names.h"

using waku::kernel::processNamesMatch;

TEST(KernelProcessNames, IgnoreCaseAndExtension) {
  EXPECT_TRUE(processNamesMatch(QStringLiteral("Firefox"), QStringLiteral("firefox.exe")));
  EXPECT_TRUE(processNamesMatch(QStringLiteral("firefox.exe"), QStringLiteral("FIREFOX")));
  EXPECT_TRUE(processNamesMatch(QStringLiteral("wt.exe"), QStringLiteral("wt.exe")));
  EXPECT_TRUE(processNamesMatch(QStringLiteral(" slack "), QStringLiteral("slack.exe")));
  EXPECT_FALSE(processNamesMatch(QStringLiteral("fire"), QStringLiteral("firefox.exe")));
  EXPECT_FALSE(processNamesMatch(QString(), QString()));
  EXPECT_FALSE(processNamesMatch(QStringLiteral(".exe"), QStringLiteral("a.exe")));
}
