#include <SMBR/Scheduler.hpp>
#include <SMBR/VirtualModulesFactory.hpp>
#include <SMBR/ConsoleReportChannel.hpp>
#include <Poco/NumberParser.h>

#include <chrono>
#include <cmath>
#include <csignal>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
    volatile std::sig_atomic_t interruptedSignal = 0;

    void interrupt(int signal) {
        interruptedSignal = signal;
    }

    void usage(const char * executable) {
        std::cout << "Usage: " << executable << " <script.recipe> [name=value ...]\n"
                  << "Runs a recipe using virtual modules. Omitted arguments use script defaults.\n"
                  << "Argument names must not include '$'. Press Ctrl+C to stop.\n";
    }

    void printVariables(const char * label, const ScriptVariables & variables) {
        std::cout << label << ":\n";
        for (const auto & [name, value] : variables) {
            std::cout << "  " << name << '='
                      << std::setprecision(std::numeric_limits<double>::max_digits10) << value << '\n';
        }
        if (variables.empty()) std::cout << "  (none)\n";
        std::cout << std::flush;
    }
}

int main(int argc, char ** argv) {
    if (argc == 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        usage(argv[0]);
        return 0;
    }
    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    try {
        ScriptVariables variables;
        for (int i = 2; i < argc; ++i) {
            const std::string argument = argv[i];
            const auto separator = argument.find('=');
            if (separator == std::string::npos || separator == 0 || separator + 1 == argument.size()) {
                throw std::invalid_argument("Expected name=value, got '" + argument + "'");
            }
            const auto name = argument.substr(0, separator);
            if (name.front() == '$') {
                throw std::invalid_argument("Use argument names without '$': " + name);
            }
            const auto text = argument.substr(separator + 1);
            const double value = Poco::NumberParser::parseFloat(text);
            if (!std::isfinite(value)) {
                throw std::invalid_argument("Argument '" + name + "' must be finite");
            }
            if (!variables.emplace(name, value).second) {
                throw std::invalid_argument("Duplicate argument '" + name + "'");
            }
        }

        std::signal(SIGINT, interrupt);
        std::signal(SIGTERM, interrupt);

        auto virtualModules = VirtualModulesFactory::create();

        virtualModules->reporting()->registerReportChannel("default", std::make_shared<ConsoleReportChannel>());

        Scheduler scheduler(virtualModules);

        scheduler.setScriptFromFile(argv[1]);
        std::cout << "Loaded " << argv[1] << " (virtual modules)\n";
        printVariables("Defaults", scheduler.getScript().variables);

        const auto processId = scheduler.start(variables);
        printVariables("Effective arguments", scheduler.getRuntimeInfo().variables);
        bool stopRequested = false;
        while (true) {
            if (interruptedSignal && !stopRequested) {
                scheduler.stop();
                stopRequested = true;
            }

            const auto info = scheduler.getRuntimeInfo();
            if (info.processId == processId && info.stopped) {
                std::cout << info.finishMessage << std::endl;
                if (interruptedSignal) return 128 + interruptedSignal;
                return info.finishMessage == "Successfully finished" ? 0 : 1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    } catch (const std::exception & e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
}
