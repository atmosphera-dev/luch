#include "queue.h"

#include <QDebug>

namespace {

// Names of the queue's signals in the order they were emitted.
void recordSignals(Luch::TargetQueue &queue, QStringList &log)
{
    using Luch::TargetQueue;
    QObject::connect(&queue, &TargetQueue::targetRemoved, [&log](quint64 identity) {
        log << QStringLiteral("removed %1").arg(identity);
    });
    QObject::connect(&queue, &TargetQueue::countChanged,
                     [&log] { log << QStringLiteral("count"); });
    QObject::connect(&queue, &TargetQueue::targetJoined,
                     [&log] { log << QStringLiteral("joined"); });
    QObject::connect(&queue, &TargetQueue::cursorChanged,
                     [&log] { log << QStringLiteral("cursor"); });
    QObject::connect(&queue, &TargetQueue::currentChanged,
                     [&log] { log << QStringLiteral("current"); });
    QObject::connect(&queue, &TargetQueue::payloadChanged,
                     [&log] { log << QStringLiteral("payload"); });
}

bool checkState(const char *step, const Luch::TargetQueue &queue, quint64 current,
                int cursor, QStringList &log, const QStringList &expectedLog)
{
    const bool passed = queue.currentId() == current && queue.cursor() == cursor
        && log == expectedLog;
    if (!passed)
        qCritical() << step << "expected" << current << cursor << expectedLog
                    << "but got" << queue.currentId() << queue.cursor() << log;
    log.clear();
    return passed;
}

// Identities 1 to 4. The cursor must follow its target, not its position, and
// only a change of the current target may announce one.
bool checkRemoveByIdentity()
{
    Luch::TargetQueue queue;
    QStringList log;
    recordSignals(queue, log);
    bool passed = checkState("empty", queue, 0, 0, log, {});
    queue.append(queue.reserveIdentity(), {}, {});
    // PickerSession relies on payloadChanged closing the change.
    passed &= checkState("first append", queue, 1, 0, log,
                         {"count", "current", "payload"});
    for (int i = 0; i < 3; ++i)
        queue.append(queue.reserveIdentity(), {}, {});
    passed &= checkState("more appends", queue, 1, 0, log,
                         {"count", "joined", "count", "joined", "count", "joined"});
    queue.moveCursor(2);
    log.clear();
    passed &= queue.removeByIdentity(1);
    passed &= checkState("before the cursor", queue, 3, 1, log,
                         {"removed 1", "count", "cursor"});
    passed &= queue.removeByIdentity(4);
    passed &= checkState("after the cursor", queue, 3, 1, log, {"removed 4", "count"});
    passed &= !queue.removeByIdentity(4);
    passed &= checkState("unknown identity", queue, 3, 1, log, {});
    passed &= queue.removeByIdentity(3);
    passed &= checkState("the current target", queue, 2, 0, log,
                         {"removed 3", "count", "cursor", "current", "payload"});
    passed &= queue.removeCurrent();
    passed &= checkState("the last target", queue, 0, 0, log,
                         {"removed 2", "count", "cursor", "current", "payload"});
    passed &= !queue.removeCurrent();
    passed &= checkState("nothing left", queue, 0, 0, log, {});
    return passed;
}

} // namespace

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
    return checkRemoveByIdentity() ? 0 : 1;
}
