#include <SMBR/ConsoleReportChannel.hpp>
#include "TestSystem.hpp"
#include <iostream>
#include <set>
#include <sstream>
#include <thread>

void require(bool condition, const std::string & message) {
    if (!condition) throw std::runtime_error(message);
}

class RedirectCout {
public:
    explicit RedirectCout(std::streambuf * buffer)
        : state_(std::cout.rdstate()), previous_(std::cout.rdbuf(buffer)) {}
    ~RedirectCout() {
        std::cout.rdbuf(previous_);
        std::cout.clear(state_);
    }
private:
    std::ios::iostate state_;
    std::streambuf * previous_;
};

class FailingBuffer : public std::streambuf {
    std::streamsize xsputn(const char *, std::streamsize) override { return 0; }
    int_type overflow(int_type) override { return traits_type::eof(); }
};

void delivery() {
    std::ostringstream output;
    {
        RedirectCout capture(output.rdbuf());
        TestSystem system({std::make_shared<ConsoleReportChannel>()});
        system.reporting()->reportEvent({"Scheduler", "Cycle starts"});
        system.reporting()->reportEvent({"Test", "N=3; literal=$; path=\\tmp; 100%"});
        system.reporting()->reportEvent({"", ""});
    } // System destruction drains the asynchronous queue before restoring cout.
    require(output.str() == "[Scheduler] Cycle starts\n[Test] N=3; literal=$; path=\\tmp; 100%\n[] \n",
            "Console event formatting or queued delivery changed");
}

void concurrentCalls() {
    std::ostringstream output;
    auto channel = std::make_shared<ConsoleReportChannel>();
    {
        RedirectCout capture(output.rdbuf());
        std::vector<std::thread> producers;
        for (int producer = 0; producer < 4; ++producer) {
            producers.emplace_back([channel, producer] {
                for (int event = 0; event < 100; ++event)
                    channel->event({std::to_string(producer), std::to_string(event)});
            });
        }
        for (auto & producer : producers) producer.join();
    }
    std::set<std::string> expected, actual;
    for (int producer = 0; producer < 4; ++producer)
        for (int event = 0; event < 100; ++event)
            expected.insert("[" + std::to_string(producer) + "] " + std::to_string(event));
    std::istringstream lines(output.str());
    std::string line;
    size_t count = 0;
    while (std::getline(lines, line)) { actual.insert(line); ++count; }
    require(count == 400 && actual == expected, "Concurrent console events were lost or interleaved");
}

void outputFailure() {
    bool rejected = false;
    {
        FailingBuffer buffer;
        RedirectCout capture(&buffer);
        try { ConsoleReportChannel().event({"test", "write failure"}); }
        catch (const std::runtime_error &) { rejected = true; }
    }
    require(rejected, "Console write failure was not reported");
}

int main() {
    try {
        delivery();
        concurrentCalls();
        outputFailure();
        std::cout << "Console report channel tests passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
