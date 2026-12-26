#pragma once

#include "focusloss.h"
#include "desktopwatch.h"

#include <QObject>

#include <functional>
#include <memory>

class QQuickWindow;

namespace Luch {

class PickerWindow : public QObject
{
    Q_OBJECT

public:
    explicit PickerWindow(QQuickWindow *window, QObject *parent = nullptr);
    ~PickerWindow() override;

    // Asked when the picker loses the focus and the user did not cause it. The
    // user always dismisses the picker, and so does any loss without an answer.
    void setFocusLossAnswer(std::function<FocusLoss()> answer);

    void show();
    void hide();
    // Gives a shown picker the focus again.
    void restore();
    // The same, but leaves a picker alone that has the focus.
    void takeFocus();

Q_SIGNALS:
    // The user or the compositor put the picker away; it is already hidden.
    void dismissed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void dismiss();
    void askForFocus();
    void onDesktopEvent(DesktopEvent event);
    void onFocusLost();
    bool userTookFocus() const;

    QQuickWindow *m_window = nullptr;
    std::function<FocusLoss()> m_focusLossAnswer;
    std::unique_ptr<DesktopWatch> m_watch;
    // The last input since the picker became active was the user turning away.
    bool m_userLeaving = false;
    bool m_shown = false;
    bool m_wasActive = false;
    bool m_takingBack = false; // asked for the focus, not active yet
};

} // namespace Luch
