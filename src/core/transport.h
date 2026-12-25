#pragma once

#include <QString>

#include "delivery.h"

namespace Luch {

struct LaunchRequest;

// Hands a launch to a browser that is already running.
class Transport
{
public:
    virtual ~Transport() = default;

    // Only begins the hand-over; done follows the rules in delivery.h. A
    // decline leaves the caller to start the original command.
    virtual void open(const LaunchRequest &request, const QString &token,
                      DeliveryCallback done) = 0;
};

} // namespace Luch
