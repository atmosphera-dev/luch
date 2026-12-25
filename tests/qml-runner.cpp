#include "urltools.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QtQuickTest/quicktest.h>

// Gives the QML tests the real suffix lookup instead of a stand-in.
class QmlTestSetup : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty(
            QStringLiteral("realUrlTools"), &m_urlTools);
    }

private:
    Luch::UrlTools m_urlTools;
};

QUICK_TEST_MAIN_WITH_SETUP(luch_qml, QmlTestSetup)
#include "qml-runner.moc"
