#include <QCoreApplication>
#include <QDebug>
#include <QEvent>
#include <QGenericPlugin>
#include <QKeyEvent>
#include <QWindow>

// Presses Escape in the first window that gets the focus.
class EscapeKey : public QObject
{
    Q_OBJECT

public:
    EscapeKey() { QCoreApplication::instance()->installEventFilter(this); }

private:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (!m_window && event->type() == QEvent::FocusIn && qobject_cast<QWindow *>(watched)) {
            m_window = watched;
            // Posted: the window has to take the focus first.
            QCoreApplication::postEvent(
                watched, new QKeyEvent(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier));
        } else if (watched == m_window && event->type() == QEvent::KeyPress) {
            QCoreApplication::instance()->removeEventFilter(this);
            qInfo("escape-key: delivered");
        }
        return false;
    }

    QObject *m_window = nullptr;
};

class EscapeKeyPlugin : public QGenericPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "escape-key.json")

public:
    QObject *create(const QString &, const QString &) override { return new EscapeKey; }
};

#include "escape-key.moc"
