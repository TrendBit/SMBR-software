#include "SMBR/ConsoleReportChannel.hpp"

#include <iostream>
#include <stdexcept>

void ConsoleReportChannel::event(Event event) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << '[' << event.source << "] " << event.text << std::endl;
    if (!std::cout) {
        throw std::runtime_error("Failed to report event to the console");
    }
}
