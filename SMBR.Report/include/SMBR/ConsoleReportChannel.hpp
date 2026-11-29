#pragma once

#include <SMBR/IReportChannel.hpp>
#include <mutex>

class ConsoleReportChannel : public IReportChannel {
public:
    using Ptr = std::shared_ptr<ConsoleReportChannel>;

    void event(Event event) override;

private:
    std::mutex mutex_;
};
