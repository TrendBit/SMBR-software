#include "TestSystem.hpp"
#include <SMBR/Exceptions.hpp>
#include <SMBR/Interpreter.hpp>
#include <SMBR/Parser.hpp>
#include <SMBR/Scheduler.hpp>
#include <SMBR/VirtualModulesFactory.hpp>
#include <Poco/Logger.h>
#include <chrono>
#include <condition_variable>
#include <iostream>

using namespace std::chrono_literals;

void require(bool condition, const std::string & message) {
    if (!condition) throw std::runtime_error(message);
}

class RecordingChannel final : public IReportChannel {
public:
    void event(Event event) override {
        {
            std::lock_guard<std::mutex> lock(mutex);
            events.push_back(std::move(event));
        }
        ready.notify_all();
    }
    std::vector<Event> waitFor(size_t count) {
        std::unique_lock<std::mutex> lock(mutex);
        require(ready.wait_for(lock, 2s, [&] { return events.size() >= count; }), "Report events were not delivered");
        return events;
    }
    std::vector<Event> snapshot() {
        std::lock_guard<std::mutex> lock(mutex);
        return events;
    }
private:
    std::mutex mutex;
    std::condition_variable ready;
    std::vector<Event> events;
};

ICommand::Ptr compile(const Script & script, const ScriptVariables & overrides) {
    auto context = std::make_shared<ParseContext>(script, overrides);
    return Interpreter::build(script.getNamedBlock("main"), context);
}

void run(const Script & script, const ScriptVariables & overrides, ISystemModule::Ptr system) {
    auto command = compile(script, overrides);
    auto stack = std::make_shared<Stack>([](const Stack::Data &) {});
    auto runtime = std::make_shared<RunContext>(stack, std::move(system));
    runtime->printCb = [](const std::string &) { throw std::runtime_error("Event was sent to print output"); };
    command->run(runtime);
}

void virtualSystem(const char * recipe) {
    auto system = VirtualModulesFactory::create();
    auto channel = std::make_shared<RecordingChannel>();
    system->reporting()->registerReportChannel("test", channel);
    const auto script = Parser::parseFile(recipe);
    run(script, {}, system);
    auto events = channel->waitFor(7);
    require(events.size() == 7, "Default loop count was not used");
    for (size_t i = 0; i < 6; i += 2) {
        require(events[i].text == "Cycle starts" && events[i + 1].text == "Configured cycles: 3", "Loop event order or text changed");
    }
    require(events.back().text == "Finished 3 cycles", "Completion event was missing");
    run(script, {{"cycles", 2}}, system);
    events = channel->waitFor(12);
    require(events.size() == 12 && events[8].text == "Configured cycles: 2" && events.back().text == "Finished 2 cycles", "Argument override was not expanded");

    const auto escaped = Parser::parseContent("escapes", R"recipe(arg $N 5
main:
    notify
notify:
    event "  Cycle $N: \$literal \\ \"#\"  " # ignored $unknown
    event ""
    event plain text
)recipe");
    run(escaped, {}, system);
    events = channel->waitFor(15);
    require(events[12].text == "  Cycle 5: $literal \\ \"#\"  ", "Event escapes or spaces changed");
    require(events[13].text.empty() && events[14].text == "plain text", "Empty or unquoted event text changed");
    for (const auto & event : events) require(event.source == "Scheduler", "Event source changed");

    system->reporting()->unregisterReportChannel("test");
    run(script, {}, system);
    require(channel->snapshot().size() == 15, "Removed channel received a new event");
}

void validation() {
    for (const auto & text : {"event", R"(event "$missing")", R"(event "bad\q")", R"(event "open)"}) {
        const auto script = Parser::parseContent("invalid", std::string("main:\n    ") + text + "\n");
        bool rejected = false;
        try { compile(script, {}); }
        catch (const ArgumentException & e) {
            const std::string message = e.what();
            require(message.find("event") != std::string::npos && message.find("line 2") != std::string::npos, message);
            rejected = true;
        }
        require(rejected, std::string("Accepted invalid event: ") + text);
    }

    bool rejected = false;
    try { run(Parser::parseContent("no system", "main:\n    event \"test\"\n"), {}, nullptr); }
    catch (const std::runtime_error & e) { rejected = std::string(e.what()) == "Module is null"; }
    require(rejected, "Event silently succeeded without a system module");
}

void schedulerRun() {
    auto system = std::make_shared<TestSystem>();
    auto channel = std::make_shared<RecordingChannel>();
    system->reporting()->registerReportChannel("test", channel);
    std::promise<void> finished;
    auto done = finished.get_future();
    Scheduler scheduler(system, [&] { finished.set_value(); });
    scheduler.setScriptFromString({"events", "arg $N 3\nmain:\n    event \"Start $N\"\n    print \"done\"\n"});
    require(channel->snapshot().empty(), "Loading a recipe emitted an event");
    scheduler.start({{"N", 4}});
    require(done.wait_for(3s) == std::future_status::ready, "Scheduler did not finish");
    const auto info = scheduler.getRuntimeInfo();
    require(info.finishMessage == "Successfully finished", info.finishMessage);
    require(info.output.size() == 1 && info.output[0].message == "done", "Event appeared in print output");
    const auto events = channel->waitFor(1);
    require(events.size() == 1 && events[0].source == "Scheduler" && events[0].text == "Start 4", "Scheduler event was not delivered with overrides");
}

int main(int argc, char ** argv) {
    try {
        require(argc == 2, "Expected example recipe path");
        Poco::Logger::get("").setLevel(0);
        virtualSystem(argv[1]);
        validation();
        schedulerRun();
        std::cout << "Scheduler event tests passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
