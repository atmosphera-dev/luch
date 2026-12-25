#pragma once

#include "focusloss.h"

#include <QObject>

#include <functional>
#include <optional>

class QQuickWindow;

namespace Luch {

class PickerWindow : public QObject
{
    Q_OBJECT

public:
    explicit PickerWindow(QQuickWindow *window, QObject *parent = nullptr);

    // Asked when the picker loses the focus and the user did not cause it. The
    // user always dismisses the picker, and so does any loss without an answer.
    void setFocusLossAnswer(std::function<FocusLoss()> answer);

    void show();
    void hide();
    // Gives a shown picker the focus again.
    void restore();

Q_SIGNALS:
    // The user or the compositor put the picker away; it is already hidden.
    void dismissed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void dismiss();
    void onFocusLost();
    bool userTookFocus() const;

    QQuickWindow *m_window = nullptr;
    std::function<FocusLoss()> m_focusLossAnswer;
    // The user's input up to the last one the picker received while active.
    std::optional<quint64> m_seenInputs;
    bool m_shown = false;
    bool m_wasActive = false;
};

} // namespace Luch
