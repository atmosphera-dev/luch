#pragma once

#include "focusloss.h"

#include <QObject>

namespace Luch {

class Launcher;
class TargetQueue;

// Decides when the picker is wanted and when its process is finished. Accepted
// launches outlive the visible picker: it can be hidden while they drain, and
// a target that arrives meanwhile shows it again.
class PickerSession : public QObject
{
    Q_OBJECT

public:
    PickerSession(TargetQueue *queue, Launcher *launcher,
                  QObject *parent = nullptr);

    // Shows the picker for what is already queued. Call once wired up.
    void start();
    void dismiss();

    // For a focus loss that the user did not cause.
    FocusLoss focusLossAnswer() const;

Q_SIGNALS:
    void showRequested();
    void hideRequested();
    // The picker is still wanted, but a launch may have cost it the focus.
    void restoreRequested();
    // A link joined the shown picker, which may be without the focus.
    void focusWanted();
    void finished(int exitCode);

private:
    void onTargetJoined();
    void onLaunched(quint64 identity);
    void onCopied();
    void onFocusMayHaveMoved();
    void update();

    TargetQueue *m_queue = nullptr;
    Launcher *m_launcher = nullptr;
    bool m_started = false;
    bool m_shown = false;
    bool m_handledAny = false;
    bool m_openedAny = false;
    bool m_done = false;
};

} // namespace Luch
