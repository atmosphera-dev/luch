#pragma once

#include <QObject>
#include <QString>

class QWindow;

namespace Luch {

class FocusTokenRequester : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    virtual void requestToken(QWindow *window,
                              const QString &appId = QString()) = 0;

Q_SIGNALS:
    void tokenReady(const QString &token);
    void failed();
};

} // namespace Luch
