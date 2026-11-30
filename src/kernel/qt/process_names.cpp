#include "kernel/qt/process_names.h"

namespace waku::kernel {
namespace {

QString withoutExe(const QString& name) {
  QString lower = name.trimmed().toLower();
  if (lower.endsWith(QLatin1String(".exe"))) lower.chop(4);
  return lower;
}

}  // namespace

bool processNamesMatch(const QString& name, const QString& process) {
  const QString wanted = withoutExe(name);
  return !wanted.isEmpty() && wanted == withoutExe(process);
}

}  // namespace waku::kernel
