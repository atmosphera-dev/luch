#include "openrequests.h"

#include <QtTest>

#include <memory>

using namespace Luch;

// The relay in the resident Luch, with pickers that only exist on paper.
class OpenRequestsTest : public QObject
{
    Q_OBJECT

    const QString m_executable = QStringLiteral("/Applications/Luch Test.app/Contents/MacOS/Luch");
    std::unique_ptr<OpenRequests> m_requests;
    std::unique_ptr<QObject> m_context;
    QList<QStringList> m_started;
    QList<std::function<void()>> m_settled; // of each started picker

    static QString link(int i) { return QStringLiteral("https://example.test/%1").arg(i); }

    void submit(const QList<int> &links)
    {
        for (int i : links)
            m_requests->submit(link(i));
        QCoreApplication::processEvents();
    }

private Q_SLOTS:
    void init()
    {
        m_started.clear();
        m_settled.clear();
        m_requests = std::make_unique<OpenRequests>();
        m_context = std::make_unique<QObject>();
        relayOpenRequests(*m_requests, *m_context, m_executable,
                          [this](const QString &executable, const QStringList &links,
                                 const std::function<void()> &settled) {
                              QCOMPARE(executable, m_executable);
                              m_started << links;
                              m_settled << settled;
                          });
        m_requests->beginDelivery();
    }

    void linksThatComeTogetherShareAPicker()
    {
        submit({1, 2, 3});
        QCOMPARE(m_started, QList<QStringList>({{link(1), link(2), link(3)}}));
    }

    // macOS can split one request: the later links must not overtake the first.
    void theNextPickerWaitsForTheClaim()
    {
        submit({1});
        submit({2});
        submit({3});
        QCOMPARE(m_started, QList<QStringList>({{link(1)}}));
        m_settled.at(0)();
        QCOMPARE(m_started, QList<QStringList>({{link(1)}, {link(2), link(3)}}));
        submit({4});
        QCOMPARE(m_started.size(), 2);
        m_settled.at(1)();
        QCOMPARE(m_started.size(), 3);
        QCOMPARE(m_started.at(2), QStringList{link(4)});
    }

    void aSettledPickerHoldsNothingUp()
    {
        submit({1});
        m_settled.at(0)();
        QCOMPARE(m_started.size(), 1);
        submit({2});
        QCOMPARE(m_started, QList<QStringList>({{link(1)}, {link(2)}}));
    }

    // Nobody is left to wait for the claim, and the links must not be lost.
    void quittingStartsWhatStillWaits()
    {
        submit({1});
        submit({2, 3});
        QCOMPARE(m_started.size(), 1);
        QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
        QCoreApplication::exec();
        QCOMPARE(m_started, QList<QStringList>({{link(1)}, {link(2), link(3)}}));
    }

    void theRelayEndsWithItsContext()
    {
        submit({1});
        submit({2});
        m_context.reset();
        m_settled.at(0)();
        submit({3});
        QCOMPARE(m_started.size(), 1);
    }
};

QTEST_GUILESS_MAIN(OpenRequestsTest)
#include "open-requests.moc"
