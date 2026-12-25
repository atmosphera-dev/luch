#pragma once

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

    // True while losing focus does not mean the user left the picker: a launch
    // is outstanding, or more links wait behind the current one.
    bool outlivesFocusLoss() const;

Q_SIGNALS:
    void showRequested();
    void hideRequested();
    // The picker is still wanted, but a launch may have cost it the focus.
    void restoreRequested();
    void finished(int exitCode);

private:
    void onLaunched(quint64 identity);
    void onCopied();
    void onFocusMayHaveMoved();
    void update();

    TargetQueue *m_queue = nullptr;
    Launcher *m_launcher = nullptr;
    bool m_started = false;
    bool m_shown = false;
    bool m_handledAny = false;
    bool m_done = false;
};

} // namespace Luch
