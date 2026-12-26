#pragma once

#include <QString>

#include <string>

namespace Luch {

// The absolute path for a Windows function, in the form without a length limit.
std::wstring nativePath(const QString &path);

} // namespace Luch
