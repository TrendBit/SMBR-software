#pragma once

#include "IReportChannel.hpp"
#include <memory>
#include <set>
#include <string>

class IReporting {
public:
    using Ptr = std::shared_ptr<IReporting>;
    virtual ~IReporting() = default;

    virtual void registerReportChannel(std::string name, IReportChannel::Ptr channel) = 0;
    virtual void unregisterReportChannel(std::string name) = 0;
    virtual std::set<std::string> listReportChannels() = 0;
    virtual void reportEvent(Event event) = 0;
};
