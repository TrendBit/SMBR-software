#include "TestSystem.hpp"
#include <SMBR/VirtualModulesFactory.hpp>
#include <Poco/Logger.h>
#include <atomic>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>

using namespace std::chrono_literals;

void require(bool condition, const std::string & message) {
    if (!condition) throw std::runtime_error(message);
}

class RecordingChannel : public IReportChannel {
public:
    void event(Event event) override {
        events.push_back(std::move(event));
        threads.push_back(std::this_thread::get_id());
    }
    // Only read after the reporter has joined its worker.
    std::vector<Event> events;
    std::vector<std::thread::id> threads;
};

class BlockingChannel : public IReportChannel {
private:
    std::promise<void> enteredPromise;
    std::promise<void> releasePromise;
    std::shared_future<void> released;
    std::atomic_bool announced{false};
public:
    BlockingChannel() : released(releasePromise.get_future().share()), entered(enteredPromise.get_future()) {}

    void event(Event) override {
        if (!announced.exchange(true)) enteredPromise.set_value();
        released.wait();
    }
    void release() { releasePromise.set_value(); }
    std::future<void> entered;
};

class ThrowingChannel : public IReportChannel {
public:
    explicit ThrowingChannel(bool nonStandard) : nonStandard(nonStandard) {}
    void event(Event) override {
        if (nonStandard) throw 42;
        throw std::runtime_error("Test channel failure");
    }
private:
    bool nonStandard;
};

void asynchronousDelivery() {
    auto gate = std::make_shared<BlockingChannel>();
    auto first = std::make_shared<RecordingChannel>();
    auto second = std::make_shared<RecordingChannel>();
    auto report = std::make_unique<TestSystem>(std::vector<IReportChannel::Ptr>{gate, first, second});
    Event original{"Scheduler", "started"};
    auto producer = std::async(std::launch::async, [&] { report->reporting()->reportEvent(original); });
    const bool returned = producer.wait_for(2s) == std::future_status::ready;
    const bool entered = gate->entered.wait_for(2s) == std::future_status::ready;
    if (!returned || !entered) {
        gate->release();
        producer.get();
        report.reset();
        throw std::runtime_error("event() blocked on channel I/O or did not dispatch");
    }
    producer.get();
    original.text = "changed after enqueue";
    report->reporting()->reportEvent({"Scheduler", "finished"});

    auto shutdown = std::async(std::launch::async, [owned = std::move(report)]() mutable { owned.reset(); });
    const bool waited = shutdown.wait_for(50ms) == std::future_status::timeout;
    gate->release();
    shutdown.get();
    require(waited, "Destruction did not wait for queued delivery");
    for (const auto & channel : {first, second}) {
        require(channel->events.size() == 2, "Shutdown lost an event");
        require(channel->events[0].source == "Scheduler" && channel->events[0].text == "started", "Queued event did not own its data");
        require(channel->events[1].text == "finished", "FIFO delivery order changed");
        require(channel->threads[0] != std::this_thread::get_id(), "Channel ran on the main thread");
        require(channel->threads[0] == channel->threads[1], "Events used different workers");
    }
    require(first->threads == second->threads, "Channels did not share one worker");
}

void channelFailures() {
    auto first = std::make_shared<RecordingChannel>();
    auto second = std::make_shared<RecordingChannel>();
    {
        TestSystem report({std::make_shared<ThrowingChannel>(false), first,
                             std::make_shared<ThrowingChannel>(true), second});
        report.reporting()->reportEvent({"sensor", "one"});
        report.reporting()->reportEvent({"sensor", "two"});
    }
    require(first->events.size() == 2 && second->events.size() == 2, "A failing channel interrupted delivery");
    require(first->events[1].text == "two" && second->events[1].text == "two", "Worker stopped after channel failure");
}

void concurrentProducers() {
    auto first = std::make_shared<RecordingChannel>();
    auto second = std::make_shared<RecordingChannel>();
    {
        TestSystem report({first, second});
        std::vector<std::thread> producers;
        for (int producer = 0; producer < 4; ++producer) {
            producers.emplace_back([&, producer] {
                for (int index = 0; index < 100; ++index) {
                    report.reporting()->reportEvent({std::to_string(producer), std::to_string(index)});
                }
            });
        }
        for (auto & producer : producers) producer.join();
    }
    require(first->events.size() == 400 && second->events.size() == 400, "Concurrent reporting lost events");
    int next[4]{};
    for (size_t i = 0; i < first->events.size(); ++i) {
        const auto & event = first->events[i];
        require(event.source == second->events[i].source && event.text == second->events[i].text, "Channels saw different orders");
        require(std::stoi(event.text) == next[std::stoi(event.source)]++, "Producer event order changed");
    }
}

void namedChannels() {
    auto gate = std::make_shared<BlockingChannel>();
    auto original = std::make_shared<RecordingChannel>();
    auto replacement = std::make_shared<RecordingChannel>();
    {
        TestSystem report({gate});
        ISystemModule & system = report;
        system.reporting()->registerReportChannel("output", original);
        require(system.reporting()->listReportChannels() == std::set<std::string>{"0", "output"}, "Registered names missing");
        system.reporting()->unregisterReportChannel("unknown");
        report.reporting()->reportEvent({"test", "before replacement"});
        if (gate->entered.wait_for(2s) != std::future_status::ready) {
            gate->release();
            throw std::runtime_error("Worker did not enter blocking channel");
        }
        system.reporting()->registerReportChannel("output", replacement);
        report.reporting()->reportEvent({"test", "after replacement"});
        system.reporting()->unregisterReportChannel("output");
        report.reporting()->reportEvent({"test", "after removal"});
        system.reporting()->unregisterReportChannel("0");
        require(system.reporting()->listReportChannels().empty(), "Removed names remained registered");
        report.reporting()->reportEvent({"test", "no channels"});
        gate->release();
    }
    require(original->events.size() == 1 && original->events[0].text == "before replacement", "Replacement changed queued destinations");
    require(replacement->events.size() == 1 && replacement->events[0].text == "after replacement", "Removal changed queued destinations");

    // Exercise the production virtual system through the public interface.
    auto system = VirtualModulesFactory::create();
    system->reporting()->registerReportChannel("journal", original);
    system->reporting()->registerReportChannel("journal", replacement);
    require(system->reporting()->listReportChannels() == std::set<std::string>{"journal"}, "Virtual registry replacement failed");
    system->reporting()->unregisterReportChannel("journal");
    require(system->reporting()->listReportChannels().empty(), "Virtual registry removal failed");
    bool rejected = false;
    try { system->reporting()->registerReportChannel("", original); }
    catch (const std::invalid_argument &) { rejected = true; }
    require(rejected, "Empty channel name was accepted");
}

void reportingLifetime() {
    auto system = VirtualModulesFactory::create();
    auto reporting = system->reporting();
    require(reporting && reporting == system->reporting(), "System did not return a stable reporting service");
    auto channel = std::make_shared<RecordingChannel>();
    reporting->registerReportChannel("test", channel);
    system.reset();
    reporting->reportEvent({"test", "after system destruction"});
    reporting.reset(); // Last owner drains and joins the worker.
    require(channel->events.size() == 1 && channel->events[0].text == "after system destruction", "Reporting service did not retain its state or drain");
}

int main() {
    try {
        Poco::Logger::get("").setLevel(0);
        asynchronousDelivery();
        channelFailures();
        concurrentProducers();
        namedChannels();
        reportingLifetime();
        bool rejected = false;
        try { TestSystem invalid(std::vector<IReportChannel::Ptr>{nullptr}); }
        catch (const std::invalid_argument &) { rejected = true; }
        require(rejected, "Null channel was accepted");
        { TestSystem disabled(std::vector<IReportChannel::Ptr>{}); disabled.reporting()->reportEvent({"test", "disabled"}); }
        std::cout << "System report tests passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
