#include "offlineworker.h"

#include "networksandbox.h"

namespace Luch {

OfflineWorker::OfflineWorker(QObject *parent)
    : QThread(parent)
{
}

OfflineWorker::~OfflineWorker()
{
    quit();
    wait();
}

void OfflineWorker::run()
{
    installNetworkSandbox();
    exec();
}

} // namespace Luch

#include "offlineworker.moc"
