#include "urltools.h"

#include "listsdir.h"

#include <QDebug>

namespace Luch {

UrlTools::UrlTools(QObject *parent)
    : QObject(parent)
{
    const QString dir = listsDir();
    if (!m_tld.load(dir + QStringLiteral("/public_suffix_list.dat")))
        qWarning() << "urltools: public suffix list failed to load from"
                   << dir;
}

QString UrlTools::eTLDPlusOne(const QString &host) const
{
    return m_tld.eTLDPlusOne(host);
}

QString UrlTools::normalizeDomain(const QString &host) const
{
    return Luch::normalizeDomain(host);
}

} // namespace Luch
