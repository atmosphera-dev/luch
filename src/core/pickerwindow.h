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

    // While it answers true, losing focus does not dismiss the picker.
    void setKeepOpenOnDeactivate(std::function<bool()> predicate);

    void show();
    void hide();
    // Brings a shown picker back after a browser launch. The browser may take
    // focus before or after this, so losing focus dismisses the picker only
    // once it has become active again.
    void restore();

Q_SIGNALS:
    // The user or the compositor put the picker away; it is already hidden.
    void dismissed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void dismiss();

    QQuickWindow *m_window = nullptr;
    std::function<bool()> m_keepOpenOnDeactivate;
    bool m_shown = false;
    bool m_wasActive = false;
};

} // namespace Luch
