#include "bravecleanurlplugin.h"

#include "listsdir.h"

#include <QDebug>
#include <QUrl>

void BraveCleanUrlPlugin::init(const QVariantMap &userConfig)
{
    Q_UNUSED(userConfig); // no plugin-specific settings yet

    const QString dir = Luch::listsDir();
    if (!m_cleaner.loadLists(dir))
        qWarning() << "brave-clean-url: some lists failed to load from"
                   << dir;
}

QVariantMap BraveCleanUrlPlugin::augment(
    const QVariantMap &chainState,
    const QVariantMap &priorSlices) const
{
    Q_UNUSED(priorSlices);

    // Only http(s) URL targets are actionable.
    if (chainState.value(QStringLiteral("kind")).toString()
        != QLatin1String("url"))
        return {};
    const QUrl url(chainState.value(QStringLiteral("url")).toString());
    if (url.scheme() != QLatin1String("http")
        && url.scheme() != QLatin1String("https"))
        return {};

    const Luch::CleanResult result = m_cleaner.strip(url);
    QVariantMap slice{
        {QStringLiteral("strippedCount"), result.strippedCount},
        {QStringLiteral("strippedParams"), result.strippedParams},
    };
    if (result.changed)
        slice.insert(QStringLiteral("url"), result.url);
    return slice;
}
