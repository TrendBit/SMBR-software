#pragma once

#include <memory>
#include <string>
#include <deque>
#include <ostream>
#include <Poco/Timestamp.h>
#include <vector>
#include <map>

// Names do not include the '$' used in recipe source.
using ScriptVariables = std::map<std::string, double>;

struct ScriptInfo {
    std::string name;
    std::string content;
    // Declared defaults derived from recipe source.
    ScriptVariables variables;
};

enum class ScriptState {
    NoScript,
    Ready,
    Queued,
    Running,
    Stopping,
    Finished,
    Stopped,
    Failed
};

struct ScriptStatus {
    std::string name;
    ScriptState status = ScriptState::NoScript;
};

struct OutputLine {
    Poco::Timestamp time; 
    std::string message;
};

struct RuntimeInfo {
    unsigned long long processId = 0;
    std::string name;
    bool started = false;
    bool stopped = false;
    std::deque <OutputLine> output;
    std::deque <OutputLine> errors;
    std::string finishMessage;
    Poco::Timestamp startTime;
    std::vector <int> stack;    
    // Effective values for this execution, including defaults.
    ScriptVariables variables;
};


class IScheduler {
    public:
        typedef std::shared_ptr <IScheduler> Ptr;

        virtual ~IScheduler() = default;

        /**
         * Start the script with overrides for declared variables, returns process id.
         * Omitted variables use their script defaults on every start.
         */
        virtual unsigned long long start(const ScriptVariables & variables) = 0;
        virtual void stop() = 0;

        virtual void setScriptFromString(const ScriptInfo & ) = 0;
        virtual void setScriptFromFile(const std::string & filename) = 0;

        virtual ScriptInfo getScript() const = 0;
        // Lightweight snapshot; does not copy script content or runtime buffers.
        virtual ScriptStatus getStatus() const = 0;
        virtual RuntimeInfo getRuntimeInfo() const = 0;
};

std::ostream& operator<<(std::ostream& os, const OutputLine& line);
std::ostream& operator<<(std::ostream& os, const RuntimeInfo& info);
std::ostream& operator<<(std::ostream& os, const ScriptInfo& info);
