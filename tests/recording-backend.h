#pragma once

#include "launcherbackend.h"
#include "launchrequest.h"

#include <utility>

// Stands in for the platform: records what would be started. Commands report
// at once. Applications wait for answerApplication(), like the system's answer.
class RecordingBackend : public Luch::LauncherBackend
{
public:
    struct Delivery {
        Luch::LaunchRequest request;
        QString token;
    };
    QList<Delivery> commands;
    QList<Luch::LaunchRequest> applications;
    QStringList clipboards;
    Done heldApplication;
    QString applicationPath; // the one exec that is an application
    QString environmentMark;
    bool commandStarts = true;
    bool copies = true;

    bool isApplication(const QString &exec) const override
    {
        return !applicationPath.isEmpty() && exec == applicationPath;
    }
    QProcessEnvironment childEnvironment() const override
    {
        QProcessEnvironment environment = LauncherBackend::childEnvironment();
        environment.insert(QStringLiteral("LUCH_TEST_MARK"), environmentMark);
        return environment;
    }
    void open(const Luch::LaunchRequest &request, const QString &token,
              Done done) override
    {
        if (request.application) {
            applications.append(request);
            heldApplication = std::move(done);
            return;
        }
        commands.append({request, token});
        done(commandStarts,
             commandStarts ? QString()
                           : QStringLiteral("Failed to start %1").arg(request.program));
    }
    bool persistClipboard(const QString &text) override
    {
        clipboards.append(text);
        return copies;
    }

    void answerApplication(bool ok, const QString &error = {})
    {
        std::exchange(heldApplication, nullptr)(ok, error); // may delete us
    }
};
