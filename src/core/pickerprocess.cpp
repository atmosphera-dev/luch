#include "pickerprocess.h"

#include <QDebug>
#include <QProcess>

#include <memory>
#include <utility>

namespace Luch {

namespace {
const QByteArray kClaimSettled = QByteArrayLiteral("claim settled\n");
}

QString reportClaimOption()
{
    return QStringLiteral("report-claim");
}

void startPicker(const QString &executable, const QStringList &links,
                 const std::function<void()> &settled)
{
    const auto done = std::make_shared<bool>(false);
    const auto settleOnce = [settled, done] {
        if (!std::exchange(*done, true))
            settled();
    };
    // Nobody owns it while the picker runs: destroying it would kill the picker,
    // which has to outlive us.
    auto *const picker = new QProcess;
    picker->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    picker->setStandardInputFile(QProcess::nullDevice());
    Platform::detachFromTerminal(*picker);

    QObject::connect(picker, &QProcess::readyReadStandardOutput, picker, [picker, settleOnce] {
        while (picker->canReadLine()) {
            if (picker->readLine() == kClaimSettled)
                settleOnce();
        }
    });
    QObject::connect(picker, &QProcess::finished, picker, [picker, settleOnce] {
        picker->deleteLater();
        settleOnce();
    });
    const auto notStarted = [picker, done, settleOnce] {
        if (*done)
            return;
        qWarning().noquote() << QStringLiteral("luch: could not start the picker:")
                             << picker->errorString();
        picker->deleteLater();
        settleOnce();
    };
    QObject::connect(picker, &QProcess::errorOccurred, picker,
                     [notStarted](QProcess::ProcessError error) {
                         if (error == QProcess::FailedToStart)
                             notStarted();
                     });
    picker->start(executable, QStringList{QStringLiteral("--") + reportClaimOption()} + links);
    // Before 6.7, Qt sends no signal if it has no file descriptor for the pipes.
    if (picker->state() == QProcess::NotRunning)
        notStarted();
}

void reportClaim()
{
    Platform::writeLastOutput(kClaimSettled);
}

} // namespace Luch
