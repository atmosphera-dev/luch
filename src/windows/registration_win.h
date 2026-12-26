#pragma once

#include <QString>

namespace Luch {

// What Windows is told to run for a link or a file; it puts that in place of %1.
QString commandForLinks(const QString &executable);

} // namespace Luch
