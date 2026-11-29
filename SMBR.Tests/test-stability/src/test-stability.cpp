#include <iostream>
#include <fstream>
#include <sstream>
#include <thread>
#include <SMBR/APITester.hpp>
#include <SMBR/Log.hpp>

//handle sig int
#include <signal.h>
#include <atomic>

#include <Poco/ConsoleChannel.h>
#include <Poco/Logger.h>
#include <Poco/Message.h>

std::atomic_bool running = true;

void sigintHandler(int sig) {
    running = false;
}

int main(int argc, char* argv[]) {
    try {

        SMBR::initConsoleLogs(Poco::Message::PRIO_TRACE);
        
       std::string host = "127.0.0.1";
        if (argc > 1) {
            host = argv[1];
        }
        
        APIClientParams params;
        params.host = host;
        APITester tester(params);

        tester.capture();
        
        //sleep 1s
        std::this_thread::sleep_for(std::chrono::seconds(1));

        if (tester.captureDone()){
            std::cout << "Capture done" << std::endl;
        } else {
            std::cout << "Capture not done" << std::endl;
        }

        tester.retrieveLast();
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
            
    return 0;
}
