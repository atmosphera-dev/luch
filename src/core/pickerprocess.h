#pragma once

#include <QString>
#include <QStringList>

#include <functional>

class QByteArray;
class QProcess;

namespace Luch {

namespace Platform {
// Before the start: what ends the programs of our terminal must not reach it.
void detachFromTerminal(QProcess &picker);
// Writes to the standard output, if there is one, and closes that for good.
// Whoever reads it may be gone, which does no harm.
void writeLastOutput(const QByteArray &text);
} // namespace Platform

// Internal, not in --help: asks a picker to call reportClaim().
QString reportClaimOption();

// Starts a picker that outlives this process. settled is called once: when the
// picker has claimed the queue or handed its links over, or else has ended.
void startPicker(const QString &executable, const QStringList &links,
                 const std::function<void()> &settled);

// The picker's answer, on its standard output. That is closed for good after it.
void reportClaim();

} // namespace Luch
