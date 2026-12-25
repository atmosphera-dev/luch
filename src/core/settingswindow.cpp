#include "settingswindow.h"

#include "platform.h"
#include "settings.h"

#include <QDebug>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

namespace Luch {

SettingsWindow::SettingsWindow(Settings &settings, const QUrl &source)
    : m_settings(settings)
    , m_source(source)
{
}

SettingsWindow::~SettingsWindow() = default;

bool SettingsWindow::show()
{
    const bool reopen = m_engine != nullptr;
    if (!reopen) {
        auto engine = std::make_unique<QQmlApplicationEngine>();
        engine->setInitialProperties(
            {{QStringLiteral("settings"), QVariant::fromValue(&m_settings)}});
        engine->load(m_source);
        if (engine->rootObjects().isEmpty()) {
            qCritical() << "luch: settings UI failed to load";
            return false;
        }
        m_engine = std::move(engine);
    }

    auto *window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
    if (reopen)
        window->showNormal();
    Platform::activateSettingsWindow(window);
    return true;
}

} // namespace Luch
