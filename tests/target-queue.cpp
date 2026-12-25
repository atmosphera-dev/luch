#include "queue.h"

#include <QDebug>

static bool checkRemoveLaunchedTarget()
{
    Luch::TargetQueue queue;
    const auto aId = queue.reserveIdentity();
    const auto bId = queue.reserveIdentity();
    queue.append(aId, Luch::Target{}, {});
    queue.append(bId, Luch::Target{}, {});
    queue.moveCursor(1);
    int changes = 0;
    QObject::connect(&queue, &Luch::TargetQueue::currentChanged,
                     [&] { ++changes; });
    return queue.remove(aId) && queue.currentId() == bId && changes == 0
        && queue.cursor() == 0 && queue.count() == 1 && !queue.remove(aId);
}

int main()
{
    Luch::TargetQueue queue;
    Luch::Target a, b;
    a.raw = QStringLiteral("https://a.example.test");
    b.raw = QStringLiteral("https://b.example.test");
    const auto aId = queue.reserveIdentity();
    const auto bId = queue.reserveIdentity();
    const QString url = QStringLiteral("url");
    const auto stage = QStringLiteral("unwrap");
    const QVariantMap aResult{{url, a.raw + QStringLiteral("/resolved")}};
    int notifications = 0;
    QObject::connect(&queue, &Luch::TargetQueue::payloadChanged,
                     [&] { ++notifications; });

    queue.append(aId, a, stage);
    queue.append(bId, b, QString{});
    queue.moveCursor(1);
    const int before = notifications;
    queue.updatePayload(aId, aResult, stage);
    if (queue.currentRaw() != b.raw || !queue.currentPayload().isEmpty()
        || !queue.currentProcessing().isEmpty() || notifications != before) {
        qCritical() << "A changed B's visible state";
        return 1;
    }
    queue.moveCursor(-1);
    if (queue.currentPayload() != aResult || queue.currentProcessing() != stage) {
        qCritical() << "A lost its own URL or processing state while hidden";
        return 1;
    }
    queue.updatePayload(aId, aResult, QString{});
    if (!queue.currentProcessing().isEmpty()) {
        qCritical() << "Finished stage still processing";
        return 1;
    }
    queue.removeCurrent();
    queue.updatePayload(aId, aResult, stage);
    if (queue.currentRaw() != b.raw || !queue.currentPayload().isEmpty()
        || !queue.currentProcessing().isEmpty()) {
        qCritical() << "Removed A contaminated B";
        return 1;
    }
    if (!checkRemoveLaunchedTarget()) {
        qCritical() << "Asynchronous completion disturbed a different current target";
        return 1;
    }
    return 0;
}
