#include "SMBR/ReportChannels.hpp"
#include <SMBR/Log.hpp>
#include <stdexcept>
#include <utility>

ReportChannels::ReportChannels() : worker_(&ReportChannels::run, this) {}

ReportChannels::~ReportChannels() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    ready_.notify_one();
    worker_.join();
}

void ReportChannels::registerReportChannel(std::string name, IReportChannel::Ptr channel) {
    if (name.empty()) throw std::invalid_argument("Report channel name must not be empty");
    if (!channel) throw std::invalid_argument("Report channel must not be null");
    {
        std::lock_guard<std::mutex> lock(mutex_);
        channels_[std::move(name)].swap(channel);
    } // Release a replaced channel outside the registry lock.
}

void ReportChannels::unregisterReportChannel(std::string name) {
    decltype(channels_)::node_type removed;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        removed = channels_.extract(name);
    } // Release the removed channel outside the registry lock.
}

std::set<std::string> ReportChannels::listReportChannels() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::set<std::string> result;
    for (const auto & entry : channels_) result.insert(entry.first);
    return result;
}

void ReportChannels::reportEvent(Event event) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) throw std::runtime_error("Report dispatcher is stopping");
        if (channels_.empty()) return;
        Pending pending{std::move(event), {}};
        for (const auto & entry : channels_) pending.channels.push_back(entry.second);
        events_.push_back(std::move(pending));
    }
    ready_.notify_one();
}

void ReportChannels::run() {
    while (true) {
        Pending next;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            ready_.wait(lock, [this] { return stopping_ || !events_.empty(); });
            if (events_.empty()) return;
            next = std::move(events_.front());
            events_.pop_front();
        }
        for (const auto & channel : next.channels) {
            try {
                channel->event(next.event);
            } catch (const std::exception & e) {
                LWARNING("Report") << "Report channel failed for source '" << next.event.source << "': " << e.what() << LE;
            } catch (...) {
                LWARNING("Report") << "Report channel failed for source '" << next.event.source << "': unknown exception" << LE;
            }
        }
    }
}
