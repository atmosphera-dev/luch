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
        if (event->type() == QEvent::FocusIn && qobject_cast<QWindow *>(watched)) {
            QCoreApplication::instance()->removeEventFilter(this);
            // Posted: the window has to take the focus first.
            QCoreApplication::postEvent(
                watched, new QKeyEvent(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier));
            qInfo("escape-key: pressed");
        }
        return false;
    }
};

class EscapeKeyPlugin : public QGenericPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "escape-key.json")

public:
    QObject *create(const QString &, const QString &) override { return new EscapeKey; }
};

#include "escape-key.moc"
