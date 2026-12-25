#pragma once

#include <QObject>
#include <functional>

class QQuickWindow;

namespace Luch {

class PickerWindow : public QObject
{
    Q_OBJECT

public:
    explicit PickerWindow(QQuickWindow *window, QObject *parent = nullptr);
    void setKeepOpenOnDeactivate(std::function<bool()> predicate);

    // Shows the picker again after a browser launch. The browser may take
    // focus before or after this, so the picker closes on losing focus only
    // once it has become active again.
    void restore();

Q_SIGNALS:
    void dismissed(int exitCode);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QQuickWindow *m_window = nullptr;
    std::function<bool()> m_keepOpenOnDeactivate;
    bool m_wasActive = false;
};

} // namespace Luch
