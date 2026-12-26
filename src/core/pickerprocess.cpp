#include "pickerprocess.h"

#include <QDebug>
#include <QProcess>

#include <csignal>
#include <fcntl.h>
#include <memory>
#include <unistd.h>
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
    // Signals for our terminal or session are not meant for the picker.
    picker->setChildProcessModifier([] { ::setsid(); });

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
    // Whoever asked may have quit meanwhile. That must not end the picker, now or
    // when something else is written later.
    const auto previous = std::signal(SIGPIPE, SIG_IGN);
    [[maybe_unused]] const auto written =
        ::write(STDOUT_FILENO, kClaimSettled.constData(), size_t(kClaimSettled.size()));
    const int nowhere = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
    if (nowhere < 0 || ::dup2(nowhere, STDOUT_FILENO) < 0)
        ::close(STDOUT_FILENO);
    if (nowhere >= 0)
        ::close(nowhere);
    std::signal(SIGPIPE, previous);
}

} // namespace Luch
