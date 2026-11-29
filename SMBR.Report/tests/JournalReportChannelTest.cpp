#include <SMBR/JournalReportChannel.hpp>
#include "TestSystem.hpp"
#include <Poco/Logger.h>
#include <sys/uio.h>
#include <cerrno>
#include <iostream>
#include <system_error>
#include <vector>

namespace {
    int journalResult = 0;
    std::vector<std::vector<std::string>> submissions;

    void require(bool condition, const std::string & message) {
        if (!condition) throw std::runtime_error(message);
    }

    class RecordingChannel : public IReportChannel {
    public:
        void event(Event event) override { events.push_back(std::move(event)); }
        std::vector<Event> events;
    };
}

// Replace the native journal call for deterministic tests without a running daemon.
extern "C" int sd_journal_sendv(const struct iovec * data, int count) {
    std::vector<std::string> fields;
    for (int i = 0; i < count; ++i) {
        fields.emplace_back(static_cast<const char *>(data[i].iov_base), data[i].iov_len);
    }
    submissions.push_back(std::move(fields));
    return journalResult;
}

int main() {
    try {
        Poco::Logger::get("").setLevel(0);
        const char source[] = "Sensor%\n\0A";
        const char text[] = "100% ready\nsecond line\0tail  ";
        Event event{std::string(source, sizeof(source) - 1), std::string(text, sizeof(text) - 1)};
        JournalReportChannel journal;
        journal.event(event);
        require(submissions.size() == 1 && submissions[0].size() == 4, "Journal entry was not submitted");
        require(submissions[0][0] == "MESSAGE=" + event.text, "Journal changed message bytes");
        require(submissions[0][1] == "SMBR_SOURCE=" + event.source, "Journal changed source bytes");
        require(submissions[0][2] == "SYSLOG_IDENTIFIER=SMBR", "Journal identifier changed");
        require(submissions[0][3] == "PRIORITY=6", "Journal priority changed");

        journalResult = -EACCES;
        bool rejected = false;
        try { journal.event({"test", "permission error"}); }
        catch (const std::system_error & e) { rejected = e.code().value() == EACCES; }
        require(rejected, "Native journal error was not propagated");

        auto other = std::make_shared<RecordingChannel>();
        {
            TestSystem report({std::make_shared<JournalReportChannel>(), other});
            report.reporting()->reportEvent({"test", "still delivered"});
        }
        require(other->events.size() == 1 && other->events[0].text == "still delivered", "Journal failure interrupted another channel");
        std::cout << "Journal report channel tests passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
