#include "SMBR/JournalReportChannel.hpp"

#define SD_JOURNAL_SUPPRESS_LOCATION
#include <systemd/sd-journal.h>
#include <array>
#include <system_error>

void JournalReportChannel::event(Event event) {
    // Explicit lengths preserve event data, including newlines and embedded NULs.
    std::array<std::string, 4> fields{
        "MESSAGE=" + event.text,
        "SMBR_SOURCE=" + event.source,
        "SYSLOG_IDENTIFIER=SMBR",
        "PRIORITY=6"
    };
    std::array<iovec, 4> data;
    for (size_t i = 0; i < fields.size(); ++i) {
        data[i] = {fields[i].data(), fields[i].size()};
    }
    const int result = sd_journal_sendv(data.data(), static_cast<int>(data.size()));
    if (result < 0) {
        throw std::system_error(-result, std::generic_category(), "Failed to report event to the journal");
    }
}
