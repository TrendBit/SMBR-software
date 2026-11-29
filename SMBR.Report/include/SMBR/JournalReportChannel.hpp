#pragma once

#include <SMBR/IReportChannel.hpp>

class JournalReportChannel : public IReportChannel {
public:
    using Ptr = std::shared_ptr<JournalReportChannel>;

    void event(Event event) override;
};
