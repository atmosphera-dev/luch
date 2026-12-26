#include "emptyfocustoken.h"

#include <QtTest>

using namespace Luch;

// One empty answer for each request, later, unless it was retired.
class EmptyFocusTokenTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theLastRequestIsAnsweredLater()
    {
        EmptyFocusTokenRequester empty;
        FocusTokenRequester &requester = empty;
        QList<quint64> answered;
        connect(&requester, &FocusTokenRequester::tokenReady, this,
                [&answered](quint64 serial, const QString &token) {
                    QVERIFY(token.isEmpty());
                    answered << serial;
                });
        requester.requestToken(1, nullptr);
        QCOMPARE(answered, QList<quint64>());
        QTRY_COMPARE(answered, QList<quint64>{1});

        requester.requestToken(2, nullptr);
        requester.cancel();
        requester.requestToken(3, nullptr);
        requester.requestToken(4, nullptr);
        QTRY_COMPARE(answered, (QList<quint64>{1, 4}));
        QCoreApplication::processEvents();
        QCOMPARE(answered, (QList<quint64>{1, 4}));
    }
};

QTEST_GUILESS_MAIN(EmptyFocusTokenTest)
#include "empty-focus-token.moc"
