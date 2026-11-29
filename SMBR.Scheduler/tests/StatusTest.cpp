#include "TestSystem.hpp"
#include <SMBR/Scheduler.hpp>
#include <SMBR/Exceptions.hpp>
#include <Poco/Logger.h>
#include <chrono>
#include <iostream>
#include <thread>

using namespace std::chrono_literals;

void require(bool condition, const std::string & message) {
    if (!condition) throw std::runtime_error(message);
}

void expect(const Scheduler & scheduler, const std::string & name, ScriptState state) {
    const auto status = scheduler.getStatus();
    require(status.name == name && status.status == state, "Unexpected script status for " + name);
}

void waitFor(const Scheduler & scheduler, const std::string & name, ScriptState state) {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto status = scheduler.getStatus();
        require(status.name == name, "Selected script name changed");
        if (status.status == state) return;
        std::this_thread::sleep_for(5ms);
    }
    throw std::runtime_error("Script did not reach expected state for " + name);
}

class CleanupGate final : public ILedPanel {
public:
    CleanupGate() : entered(enteredPromise.get_future()) {}
    std::future<bool> setIntensity(float, int8_t, Source) override {
        return setIntensities(0, 0, 0, 0, Source::Recipe);
    }
    std::future<bool> setIntensities(float, float, float, float, Source) override {
        enteredPromise.set_value();
        return releasePromise.get_future();
    }
    void release() { if (!released.exchange(true)) releasePromise.set_value(true); }
private:
    std::promise<void> enteredPromise;
    std::promise<bool> releasePromise;
    std::atomic_bool released{false};
public:
    std::future<void> entered;
};

void lifecycle() {
    Scheduler scheduler(std::make_shared<TestSystem>());
    expect(scheduler, "", ScriptState::NoScript);
    scheduler.stop();
    expect(scheduler, "", ScriptState::NoScript);
    scheduler.setScriptFromString({"wait", "arg $delay 30\nmain:\n    wait $delay\n"});
    expect(scheduler, "wait", ScriptState::Ready);
    scheduler.stop();
    expect(scheduler, "wait", ScriptState::Ready);

    try { scheduler.start({{"delay", -1}}); throw std::runtime_error("Invalid start succeeded"); }
    catch (const ArgumentException &) {}
    try { scheduler.setScriptFromString({"invalid", "main:\n    unknown\n"}); throw std::runtime_error("Invalid selection succeeded"); }
    catch (const ArgumentException &) {}
    expect(scheduler, "wait", ScriptState::Ready);

    scheduler.start({});
    const auto queued = scheduler.getStatus();
    require(queued.name == "wait" && (queued.status == ScriptState::Queued || queued.status == ScriptState::Running), "Start did not publish queued/running state");
    waitFor(scheduler, "wait", ScriptState::Running);
    scheduler.stop();
    const auto stopping = scheduler.getStatus().status;
    require(stopping == ScriptState::Stopping || stopping == ScriptState::Stopped, "Stop request was not published");
    waitFor(scheduler, "wait", ScriptState::Stopped);

    scheduler.setScriptFromString({"done", "main:\n    print \"finished\"\n"});
    expect(scheduler, "done", ScriptState::Ready);
    scheduler.start({});
    waitFor(scheduler, "done", ScriptState::Finished);
    scheduler.stop();
    expect(scheduler, "done", ScriptState::Finished);

    scheduler.setScriptFromString({"failure", "main:\n    temperature 20\n"});
    scheduler.start({});
    waitFor(scheduler, "failure", ScriptState::Failed);
    scheduler.setScriptFromString({"next", "main:\n    wait 0\n"});
    expect(scheduler, "next", ScriptState::Ready);
}

void cleanup() {
    auto gate = std::make_shared<CleanupGate>();
    Scheduler scheduler(std::make_shared<TestSystem>(), {}, gate);
    struct ReleaseOnExit {
        std::shared_ptr<CleanupGate> gate;
        ~ReleaseOnExit() { gate->release(); }
    } release{gate};
    scheduler.setScriptFromString({"cleanup", "main:\n    wait 0\n"});
    scheduler.start({});
    require(gate->entered.wait_for(3s) == std::future_status::ready, "Cleanup did not start");
    require(scheduler.getRuntimeInfo().stopped, "Execution has not finished");
    expect(scheduler, "cleanup", ScriptState::Running);
    try { scheduler.start({}); throw std::runtime_error("Start succeeded before cleanup finished"); }
    catch (const ConflictException &) {}
    gate->release();
    waitFor(scheduler, "cleanup", ScriptState::Finished);
    scheduler.setScriptFromString({"after_cleanup", "main:\n    wait 0\n"});
    expect(scheduler, "after_cleanup", ScriptState::Ready);
}

int main() {
    try {
        Poco::Logger::get("").setLevel(0);
        lifecycle();
        cleanup();
        std::cout << "Scheduler status tests passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
