#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <set>
#include <thread>
#include <atomic>
#include <deque>
#include <functional>

#include <SMBR/IScheduler.hpp>
#include <SMBR/Script.hpp>
#include <SMBR/ISystemModule.hpp>
#include <SMBR/ILedPanel.hpp>
#include <SMBR/Interpreter.hpp>
#include <Poco/Timestamp.h>
#include <Poco/Thread.h>

class Scheduler : public IScheduler {
    
    public:    
        typedef std::shared_ptr <Scheduler> Ptr;
        
        Scheduler(ISystemModule::Ptr systemModule,
                  std::function<void()> onScriptFinished = {},
                  ILedPanel::Ptr ledPanel = nullptr);
        ~Scheduler();

        void setScriptFromString(const ScriptInfo & s) override;
        void setScriptFromFile(const std::string & filename) override;

        unsigned long long start(const ScriptVariables & variables) override;
        void stop() override;

        ScriptInfo getScript() const override;
        ScriptStatus getStatus() const override;
        RuntimeInfo getRuntimeInfo() const override;
        
    private:
        void run();
        
    private:

        ISystemModule::Ptr systemModule;
        std::function<void()> onScriptFinished;
        ILedPanel::Ptr ledPanel;

        struct ActiveScript {
            typedef std::shared_ptr <ActiveScript> Ptr;
            ScriptInfo info;
            Script script;
        };

        struct StartedScript {
            ActiveScript::Ptr script;
            unsigned long long processId = 0;
            ScriptVariables variables;
            ICommand::Ptr mainCommand;
        };

        void assignNewInfo(ActiveScript::Ptr as);
        // Caller holds scriptMutex.
        void checkNotRunning();

        Poco::Thread t;
        std::atomic_bool stopped;
        
        mutable std::mutex scriptMutex;
        ActiveScript::Ptr uploadedScript;
        StartedScript pendingScript;
       

        mutable std::mutex infoMutex;
        RuntimeInfo info;
        ScriptState state = ScriptState::NoScript; // Protected by infoMutex.

        std::atomic_bool bgScriptStarted;
        std::atomic_bool bgScriptStopped;

        std::atomic_ullong processId = 1;
};

