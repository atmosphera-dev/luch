#pragma once

#include <QObject>
#include <QString>

#include "effectivetld.h"

namespace Luch {

// QML-facing URL utilities backed by the engine, for the dissection
// panel's host and domain rows.
class UrlTools : public QObject
{
    Q_OBJECT

public:
    explicit UrlTools(QObject *parent = nullptr);

    // The registrable domain ("eTLD+1") for host, or "" when the host
    // has none (single label, public suffix, unknown/empty).
    Q_INVOKABLE QString eTLDPlusOne(const QString &host) const;

    // The form eTLDPlusOne() answers in, for comparing hosts with it.
    Q_INVOKABLE QString normalizeDomain(const QString &host) const;

private:
    EffectiveTld m_tld;
};

} // namespace Luch
