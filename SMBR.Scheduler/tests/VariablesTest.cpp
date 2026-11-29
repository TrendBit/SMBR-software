#include "TestSystem.hpp"
#include <SMBR/Parser.hpp>
#include <SMBR/Scheduler.hpp>
#include <SMBR/Recipes.hpp>
#include <SMBR/Exceptions.hpp>
#include "ModuleCommands.hpp"
#include <Poco/Logger.h>
#include <Poco/TemporaryFile.h>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <thread>

using namespace std::chrono_literals;

void require(bool condition, const std::string & message) {
    if (!condition) throw std::runtime_error(message);
}

template<class F>
void rejects(F && action, const std::string & message = "") {
    try { action(); }
    catch (const ArgumentException & e) {
        require(std::string(e.what()).find(message) != std::string::npos, e.what());
        return;
    }
    throw std::runtime_error("Expected ArgumentException: " + message);
}

void compile(const std::string & text, const ScriptVariables & overrides = {}) {
    auto script = Parser::parseContent("test", text);
    auto context = std::make_shared<ParseContext>(script, overrides);
    Interpreter::build(script.getNamedBlock("main"), context);
}

void waitFor(std::atomic_int & finished, int expected) {
    for (int i = 0; i < 1000; ++i) {
        if (finished.load() >= expected) return;
        std::this_thread::sleep_for(10ms);
    }
    throw std::runtime_error("Script did not finish");
}

int main() {
    try {
        Poco::Logger::get("").setLevel(0);
        const std::string source =
            "# Parameters\narg $cycles 2 # repeats\narg $delay 0.001\narg $light 0.5\n"
            "arg $precise 1.2345678901234567\n\nmain: # entry\n"
            "    loop $cycles\n        sample\n"
            "    illumination $light 0 0 0\n"
            "sample:\n    print \"sample #1 $delay / $cycles\" # expanded text\n    wait $delay\n";
        auto parsed = Parser::parseContent("test", source);
        require(parsed.variables().at("cycles") == 2, "Missing defaults");
        require(parsed.variables().at("precise") == 1.2345678901234567, "Default lost double precision");
        require(parsed.serialize() == source, "Source serialization changed");
        require(Parser::parseContent("roundtrip", parsed.serialize()).variables() == parsed.variables(), "Defaults did not round-trip");
        compile(source);
        compile("main:\n    loop 2\n        wait 0\n");
        for (const auto & invalid : {
            "arg cycles 2\nmain:\n", "arg $2cycles 2\nmain:\n",
            "arg $x 1\narg $x 2\nmain:\n", "arg $x\nmain:\n",
            "arg $x 1 extra\nmain:\n", "arg $x $other\nmain:\n",
            "arg $x nan\nmain:\n", "arg $x inf\nmain:\n",
            "arg $x 1e999\nmain:\n", "main:\narg $x 1\n",
            "main:\n    arg $x 1\n", "main:\n    wait $missing\n",
            "arg $x 1\nmain:\n    wait $X\n",
            "arg $x 1\nmain:\n    wait $x + 1\n",
            "arg $x 1\nmain:\n    wait $x+1\n"}) {
            rejects([&] { compile(invalid); });
        }
        rejects([&] { compile(source, {{"unknown", 1}}); }, "unknown");
        rejects([&] { compile(source, {{"$cycles", 1}}); }, "$cycles");
        for (double value : {-1., 2.5, 1000001., std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
            rejects([&] { compile(source, {{"cycles", value}}); }, "$cycles");
        }
        rejects([&] { compile(source, {{"delay", -1}}); }, "wait");
        rejects([&] { compile(source, {{"light", 1.1}}); }, "illumination");
        compile(source, {{"cycles", 0}, {"delay", 0}, {"light", 1}});

        // The same resolution applies to all module command numeric inputs.
        const ScriptVariables values{{"n", 0.25}, {"length", 1500}, {"samples", 750}, {"gain", 10}};
        auto light = Scripting::Illumination().parse(ScriptLine(7, "illumination $n $n $n $n"), values);
        require(light.i1 == 0.25 && light.i4 == 0.25, "Module float arguments were not bound");
        auto ojip = Scripting::Fluorometer().parse(ScriptLine(8, "measure_ojip $length $samples $gain"), values);
        require(ojip.length_ms == 1500 && ojip.sample_count == 750, "Module integer arguments were not bound");
        auto pump = Scripting::Pump().parse(ScriptLine(9, "pump -1 $n"), values);
        require(pump.volume == -1 && pump.flowrate == 0.25, "Pump inputs were not bound");

        auto module = std::make_shared<TestSystem>();
        auto leds = std::make_shared<TestLedPanel>();
        std::atomic_int finished{0};
        Scheduler scheduler(module, [&] { ++finished; }, leds);
        scheduler.setScriptFromString({"test", source, {{"spoofed", 999}}});
        require(scheduler.getScript().variables == parsed.variables(), "Metadata did not come from source");
        const auto oldInfo = scheduler.getRuntimeInfo();
        rejects([&] { scheduler.start({{"cycles", 1.5}}); }, "line");
        require(scheduler.getRuntimeInfo().processId == oldInfo.processId && leds->snapshot().empty(), "Rejected start changed state or touched hardware");
        ScriptVariables overrides{{"cycles", 3}, {"light", 0.25}, {"delay", 0.002}};
        const auto id = scheduler.start(overrides);
        overrides["cycles"] = 100;
        require(scheduler.getRuntimeInfo().processId == id && scheduler.getRuntimeInfo().variables.at("cycles") == 3, "Queued run did not snapshot values");
        waitFor(finished, 1);
        auto info = scheduler.getRuntimeInfo();
        require(info.finishMessage == "Successfully finished", info.finishMessage);
        require(info.variables.at("delay") == 0.002 && info.variables.at("precise") == parsed.variables().at("precise"), "Runtime omitted values");
        require(info.output.size() == 3 && info.output.front().message == "sample #1 0.002 / 3", "Loop count or expanded text changed");
        require(leds->snapshot().front()[0] == 0.25f, "Execution ignored override");
        scheduler.start({});
        waitFor(finished, 2);
        require(scheduler.getRuntimeInfo().variables == parsed.variables(), "Overrides leaked into subsequent run");
        require(scheduler.getRuntimeInfo().output.back().message == "sample #1 0.001 / 2", "String overrides leaked into subsequent run");
        require(leds->snapshot().at(2)[0] == 0.5f, "Default was not restored on subsequent run");
        scheduler.setScriptFromString({"cancel", "arg $delay 10\nmain:\n    wait $delay\n"});
        scheduler.start({{"delay", 5}});
        scheduler.stop();
        waitFor(finished, 3);
        require(scheduler.getRuntimeInfo().finishMessage == "Failed: Stopped" && scheduler.getRuntimeInfo().variables.at("delay") == 5, "Cancellation lost effective values");
        scheduler.setScriptFromString({"other", "main:\n    wait 0\n"});
        require(scheduler.getRuntimeInfo().name == "other" && scheduler.getRuntimeInfo().variables.empty(), "Old runtime metadata survived selection");

        const auto folder = Poco::TemporaryFile::tempName();
        std::filesystem::create_directories(folder + "/reference");
        std::ofstream(folder + "/reference/seed.recipe") << source;
        {
            Recipes recipes(folder + "/stored/", folder + "/reference/");
            require(recipes.getRecipeContent("seed").variables == parsed.variables(), "Bundled recipe lost defaults");
            recipes.replaceRecipe({"example", source, {{"spoofed", 1}}});
            recipes.reload();
            require(recipes.getRecipeContent("example").variables == parsed.variables(), "Stored recipe lost parameter metadata");
            const std::string draft = "arg $broken\nmain:\n";
            recipes.replaceRecipe({"draft", draft, {{"spoofed", 1}}});
            require(recipes.getRecipeContent("draft").content == draft && recipes.getRecipeContent("draft").variables.empty(), "Invalid draft became unreadable or retained supplied metadata");
            scheduler.setScriptFromFile(folder + "/stored/example.recipe");
            require(scheduler.getScript().content == source && scheduler.getScript().variables == parsed.variables(), "File upload lost source or defaults");
        }
        std::filesystem::remove_all(folder);
        std::cout << "Scheduler variable tests passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
