#pragma once

#include "SMBR/ReportEvent.hpp"
#include <memory>

class IReportChannel {
public:
    using Ptr = std::shared_ptr<IReportChannel>;
    virtual ~IReportChannel() = default;

    // Deliver one event. The system module invokes channels on its worker thread.
    virtual void event(Event event) = 0;
};
