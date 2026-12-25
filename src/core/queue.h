#pragma once

#include <QObject>

#include "target.h"

namespace Luch {

class TargetQueue : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int cursor READ cursor NOTIFY cursorChanged)
    Q_PROPERTY(QString currentIdentity READ currentIdentity NOTIFY currentChanged)
    Q_PROPERTY(QString currentProcessing READ currentProcessing NOTIFY payloadChanged)
    Q_PROPERTY(QString currentRaw READ currentRaw NOTIFY currentChanged)
    // Full payload of the current target: {"original": targetMap,
    // "url": <effective>, "detected": […], "trace": […]}. Slice
    // presence is the stage state — a plugin with no trace entry has
    // not delivered yet.
    Q_PROPERTY(QVariantMap currentPayload READ currentPayload NOTIFY payloadChanged)

public:
    explicit TargetQueue(QObject *parent = nullptr);

    int count() const;
    int cursor() const;

    quint64 reserveIdentity() { return m_nextIdentity++; }
    void append(quint64 identity, const Target &target, const QString &processing);
    Q_INVOKABLE bool removeCurrent();
    // Removes that target only; the cursor stays on the same current target.
    bool removeByIdentity(quint64 identity);
    Q_INVOKABLE void moveCursor(int delta);
    Q_INVOKABLE void clear();

    const Target *current() const;
    quint64 currentId() const; // 0 when the queue is empty
    QString currentIdentity() const;
    QString currentProcessing() const;
    QString currentRaw() const;
    QVariantMap currentPayload() const;

    // A complete snapshot from the owning chain, never from the cursor.
    void updatePayload(quint64 identity, const QVariantMap &payload,
                       const QString &processing);

Q_SIGNALS:
    void countChanged();
    void targetJoined(); // a target was added behind others
    void cursorChanged();
    void currentChanged();
    void payloadChanged();
    void targetRemoved(quint64 identity);

private:
    struct Entry {
        quint64 identity;
        Target target;
        QString processing;
    };
    QList<Entry> m_items;
    int m_cursor = 0;
    quint64 m_nextIdentity = 1;
};

} // namespace Luch
