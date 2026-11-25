// kernel::ConfigWatcher on a file in a temporary folder.
#include <gtest/gtest.h>

#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>

#include "kernel/qt/config_watcher.h"

using waku::kernel::ConfigWatcher;

TEST(KernelConfigWatcher, ACallbackFollowsAChangeOfTheFile) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("keys.conf"));
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("alt + a : one\n");
  }
  int calls = 0;
  QEventLoop loop;
  ConfigWatcher watcher(
      path,
      [&] {
        ++calls;
        loop.quit();
      },
      50);
  QTimer::singleShot(100, &loop, [&path] {
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append)) file.write("alt + b : two\n");
  });
  QTimer::singleShot(5000, &loop, &QEventLoop::quit);
  loop.exec();
  EXPECT_GE(calls, 1);
}

// An editor that saves by writing a new file and renaming it over the old one replaces the file:
// the watch on the folder still sees it, and the watch on the file is added again.
TEST(KernelConfigWatcher, AFileReplacedByARenameIsStillWatched) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("leader.json"));
  const QString temp = dir.filePath(QStringLiteral("leader.json.tmp"));
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("{}");
  }
  int calls = 0;
  QEventLoop loop;
  ConfigWatcher watcher(
      path,
      [&] {
        ++calls;
        loop.quit();
      },
      50);
  QTimer::singleShot(100, &loop, [&] {
    QFile file(temp);
    if (file.open(QIODevice::WriteOnly)) file.write("{\"type\": \"group\"}");
    file.close();
    QFile::remove(path);
    QFile::rename(temp, path);
  });
  QTimer::singleShot(5000, &loop, &QEventLoop::quit);
  loop.exec();
  EXPECT_GE(calls, 1);
}
