#pragma once

#include <SMBR/IReporting.hpp>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

// Named channel registry and asynchronous dispatch, composed by system implementations.
class ReportChannels : public IReporting {
public:
    ReportChannels();
    ~ReportChannels() override;
    void registerReportChannel(std::string name, IReportChannel::Ptr channel) override;
    void unregisterReportChannel(std::string name) override;
    std::set<std::string> listReportChannels() override;
    void reportEvent(Event event) override;
private:
    struct Pending {
        Event event;
        std::vector<IReportChannel::Ptr> channels;
    };
    void run();
    std::mutex mutex_;
    std::condition_variable ready_;
    std::map<std::string, IReportChannel::Ptr> channels_;
    std::deque<Pending> events_;
    bool stopping_ = false;
    std::thread worker_;
};
