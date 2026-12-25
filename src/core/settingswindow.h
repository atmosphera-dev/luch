#pragma once

#include <QUrl>

#include <memory>

class QQmlApplicationEngine;
class QQuickWindow;

namespace Luch {

class Settings;

// The settings UI in one window, created when it is first shown.
class SettingsWindow
{
public:
    explicit SettingsWindow(
        Settings &settings,
        const QUrl &source = QUrl(QStringLiteral("qrc:/Luch/ui/SettingsWindow.qml")));
    ~SettingsWindow();

    // Opens the window with the settings as they are stored now, also after it
    // was closed or minimized. Returns false if the UI cannot be loaded.
    bool show();
    void close();

private:
    QQuickWindow *window() const;

    Settings &m_settings;
    QUrl m_source;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
};

} // namespace Luch
