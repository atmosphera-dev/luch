#pragma once

#include <QObject>

class QQuickWindow;

namespace Luch {

class PickerWindow : public QObject
{
    Q_OBJECT

public:
    explicit PickerWindow(QQuickWindow *window, QObject *parent = nullptr);

    void show();
    void hide();

Q_SIGNALS:
    // The user or the compositor put the picker away; it is already hidden.
    void dismissed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void configureLayerShell();
    void dismiss();

    QQuickWindow *m_window = nullptr;
    bool m_shown = false;
    bool m_wasActive = false;
};

} // namespace Luch
