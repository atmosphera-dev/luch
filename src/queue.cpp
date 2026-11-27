#include "queue.h"

#include <utility>

namespace Luch {

TargetQueue::TargetQueue(QObject *parent)
    : QObject(parent)
{
}

int TargetQueue::count() const
{
    return m_items.size();
}

int TargetQueue::cursor() const
{
    return m_cursor;
}

void TargetQueue::append(quint64 identity, const Target &target,
                         const QString &processing)
{
    const bool first = m_items.isEmpty();
    m_items.append(Entry{identity, target, processing});
    Q_EMIT countChanged();
    if (first) {
        Q_EMIT currentChanged();
        Q_EMIT payloadChanged();
    }
}

bool TargetQueue::removeCurrent()
{
    if (m_cursor < 0 || m_cursor >= m_items.size())
        return false;
    const auto identity = m_items.takeAt(m_cursor).identity;
    if (m_cursor >= m_items.size())
        m_cursor = qMax(0, m_items.size() - 1);
    Q_EMIT targetRemoved(identity);
    Q_EMIT countChanged();
    Q_EMIT cursorChanged();
    Q_EMIT currentChanged();
    Q_EMIT payloadChanged();
    return true;
}

void TargetQueue::moveCursor(int delta)
{
    if (m_items.isEmpty())
        return;
    const int next = qBound(0, m_cursor + delta, m_items.size() - 1);
    if (next == m_cursor)
        return;
    m_cursor = next;
    Q_EMIT cursorChanged();
    Q_EMIT currentChanged();
    Q_EMIT payloadChanged();
}

void TargetQueue::clear()
{
    const auto removed = std::exchange(m_items, QList<Entry>{});
    m_cursor = 0;
    for (const auto &item : removed)
        Q_EMIT targetRemoved(item.identity);
    Q_EMIT countChanged();
    Q_EMIT cursorChanged();
    Q_EMIT currentChanged();
    Q_EMIT payloadChanged();
}

const Target *TargetQueue::current() const
{
    if (m_cursor < 0 || m_cursor >= m_items.size())
        return nullptr;
    return &m_items.at(m_cursor).target;
}

QString TargetQueue::currentIdentity() const
{
    return current() ? QString::number(m_items.at(m_cursor).identity) : QString{};
}

QString TargetQueue::currentProcessing() const
{
    return current() ? m_items.at(m_cursor).processing : QString{};
}

QString TargetQueue::currentRaw() const
{
    const Target *t = current();
    return t ? t->raw : QString();
}

QString TargetQueue::currentScheme() const
{
    const Target *t = current();
    return t ? t->scheme : QString();
}

QString TargetQueue::currentHostOrDir() const
{
    const Target *t = current();
    return t ? t->hostOrDir : QString();
}

QString TargetQueue::currentMiddle() const
{
    const Target *t = current();
    return t ? t->middle : QString();
}

QString TargetQueue::currentTail() const
{
    const Target *t = current();
    return t ? t->tail : QString();
}

QVariantMap TargetQueue::currentPayload() const
{
    const Target *t = current();
    return t ? t->pluginData : QVariantMap{};
}

void TargetQueue::updatePayload(quint64 identity, const QVariantMap &payload,
                                const QString &processing)
{
    for (qsizetype i = 0; i < m_items.size(); ++i) {
        auto &entry = m_items[i];
        if (entry.identity != identity)
            continue;
        entry.target.pluginData = payload;
        entry.processing = processing;
        if (i == m_cursor)
            Q_EMIT payloadChanged();
        return;
    }
}

} // namespace Luch
