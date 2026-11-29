#include "SMBR/Scheduler.hpp"
#include "SMBR/Parser.hpp"
#include "SMBR/Log.hpp"
#include "SMBR/Exceptions.hpp"

#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <stack>
#include <chrono>
#include <fstream>
#include <memory>
#include <list>
#include <iostream>

static const int OutputBufferSize = 100;

Scheduler::Scheduler(ISystemModule::Ptr systemModule,
                     std::function<void()> onScriptFinished,
                     ILedPanel::Ptr ledPanel)
    : systemModule(systemModule)
    , onScriptFinished(std::move(onScriptFinished))
    , ledPanel(std::move(ledPanel))
    , t("scheduler.bg")
    , stopped(false) {
    
    bgScriptStarted = false;
    bgScriptStopped = true;

    //run method in bg thread
    t.startFunc([this](){
        SMBR::threadDebug();
        run();
    });
}

Scheduler::~Scheduler(){
    stop();
    stopped = true;
    t.join();
}

void Scheduler::assignNewInfo(ActiveScript::Ptr as){
    std::scoped_lock lock(infoMutex);
    info.name = as->info.name;
    state = ScriptState::Ready;
    info.processId = 0;
    info.started = false;
    info.stopped = false;
    info.finishMessage = "";
    info.startTime.update();
    info.stack.clear();
    info.variables.clear();
}

void Scheduler::checkNotRunning(){
    if (bgScriptStarted || pendingScript.script){
        throw ConflictException("Cannot change recipe while a script is running");
    }
}


void Scheduler::setScriptFromString(const ScriptInfo & s){
    std::scoped_lock lock(scriptMutex);
    checkNotRunning();

    ActiveScript::Ptr as = std::make_shared<ActiveScript>();
    as->info = s;
    as->script = Parser::parseContent(s.name, s.content);
    as->info.variables = as->script.variables();
    auto pctx = std::make_shared<ParseContext>(as->script);
    Interpreter::build(as->script.getNamedBlock("main"), pctx);

    uploadedScript = as;
    assignNewInfo(as);
}

void Scheduler::setScriptFromFile(const std::string & filename){
    std::scoped_lock lock(scriptMutex);
    checkNotRunning();

    ActiveScript::Ptr as = std::make_shared<ActiveScript>();
    as->info.name = filename;
    as->script = Parser::parseFile(filename);
    as->info.content = as->script.serialize();
    as->info.variables = as->script.variables();
    auto pctx = std::make_shared<ParseContext>(as->script);
    Interpreter::build(as->script.getNamedBlock("main"), pctx);

    uploadedScript = as;
    assignNewInfo(as);
}

ScriptInfo Scheduler::getScript() const {
    std::scoped_lock lock(scriptMutex);
    if (uploadedScript) {
        return uploadedScript->info;
    } else {
        throw NotFoundException("No script uploaded");
    }
}

unsigned long long Scheduler::start(const ScriptVariables & variables){
    std::scoped_lock lock(scriptMutex);
    if (bgScriptStarted){
        throw ConflictException("Script already running");
    }
    if (pendingScript.script){
        throw ConflictException("Script already in queue");
    }
    if (!uploadedScript) {
        throw std::runtime_error("No script uploaded");
    } 

    // Resolve and validate the complete run before publishing anything to the worker.
    auto pctx = std::make_shared<ParseContext>(uploadedScript->script, variables);
    StartedScript next;
    next.script = uploadedScript;
    next.variables = pctx->variables;
    next.mainCommand = Interpreter::build(uploadedScript->script.getNamedBlock("main"), pctx);
    next.processId = ++processId;

    {
        std::scoped_lock infoLock(infoMutex);
        info.name = uploadedScript->info.name;
        info.processId = next.processId;
        info.started = false;
        info.stopped = false;
        info.finishMessage.clear();
        info.stack.clear();
        info.variables = next.variables;
        state = ScriptState::Queued;
        bgScriptStopped = false;
    }

    LNOTICE("Scheduler") << "Sch [FG] start called" << LE;
    pendingScript = std::move(next);

    return pendingScript.processId;
}
void Scheduler::stop(){
    LNOTICE("Scheduler") << "Sch [FG] stop called" << LE;
    
    std::scoped_lock lock(infoMutex);
    bgScriptStopped = true;
    if (state == ScriptState::Queued || state == ScriptState::Running) {
        state = ScriptState::Stopping;
    }
}

ScriptStatus Scheduler::getStatus() const {
    std::scoped_lock lock(infoMutex);
    return {info.name, state};
}

RuntimeInfo Scheduler::getRuntimeInfo() const {
    std::scoped_lock lock(infoMutex);
    return info;
}


static void stopScript(ISystemModule::Ptr systemModule, ILedPanel::Ptr ledPanel){
    //stop all modules
    auto call = [](std::future<bool> f){
        try {
            f.wait();
            f.get();
        } catch (...){
        }
    };

    if (ledPanel) {
        call(ledPanel->setIntensities(0, 0, 0, 0, ILedPanel::Source::Recipe));
    } else {
        call(systemModule->controlModule()->setIntensities(0, 0, 0, 0));
    }
    call(systemModule->controlModule()->turnOffHeater());
    call(systemModule->controlModule()->stopCuvettePump());
    call(systemModule->controlModule()->stopAerator());
    call(systemModule->controlModule()->stopMixer());
}

void Scheduler::run(){
    while (true){
        if (stopped) {
            break;
        }
        
        StartedScript as;
        {
            std::scoped_lock lock(scriptMutex);
            if (pendingScript.script) {
                as = std::move(pendingScript);
                pendingScript = {};
                bgScriptStarted = true;
            }
        }

        if (as.script) {
            ScriptState result = ScriptState::Finished;
            try {

                {
                    std::scoped_lock lock(infoMutex);
                    info.name = as.script->info.name;
                    info.processId = as.processId;
                    info.started = true;
                    info.stopped = false;
                    info.finishMessage = "";
                    info.startTime.update();
                    info.stack.clear();
                    info.variables = as.variables;
                    state = bgScriptStopped ? ScriptState::Stopping : ScriptState::Running;
                    LNOTICE("Scheduler") << "Sch [BG] script started: " << info << LE;
                }

                auto stack = std::make_shared<Stack>([&](const Stack::Data & data) {
                    std::scoped_lock lock(infoMutex);
                    info.stack = data;
                    //std::cout << "BG [STACK] " << info << std::endl;
                });

                auto rctx = std::make_shared<RunContext>(stack, systemModule, ledPanel);
                
                rctx->stopCb = [&](){
                    if (!bgScriptStarted || bgScriptStopped){
                        LNOTICE("Scheduler") << "Sch [BG] script stopped: " << "started " << bgScriptStarted << " stopped " << bgScriptStopped  << LE;
                        return true;
                    }
                    return false;
                };      

                rctx->printCb = [&](const std::string & msg){
                    std::scoped_lock lock(infoMutex);
                    OutputLine ol;
                    ol.message = msg;

                    info.output.push_back(ol);
                    if (info.output.size() > OutputBufferSize) {
                        info.output.pop_front();
                    }

                    //std::cout << "BG [PRINT] " << info << std::endl;
                };

                as.mainCommand->run(rctx);

                {
                    std::scoped_lock lock(infoMutex);
                    info.stopped = true;
                    info.finishMessage = "Successfully finished";
                    LNOTICE("Scheduler") << "Sch [BG] script finished: " << info << LE;
                }

            } catch (const ScriptStoppedException & e) {
                result = ScriptState::Stopped;
                std::scoped_lock lock(infoMutex);
                info.stopped = true;
                info.finishMessage = "Failed: " + std::string(e.what());
                LWARNING("Scheduler") << "Sch [BG] script stopped: " << info << LE;
            } catch (std::exception & e) {
                result = ScriptState::Failed;
                std::scoped_lock lock(infoMutex);
                info.stopped = true;
                std::string emsg = e.what();
                info.finishMessage = "Failed: " + emsg;
                LWARNING("Scheduler") << "Sch [BG] script failed: " << info << LE;
                
            }

            try {
                stopScript(systemModule, ledPanel);
            } catch (...){

            }

            {
                // Publish a terminal state only once cleanup is done and a new
                // selection/start can succeed. Keep the usual script -> info lock order.
                std::scoped_lock scriptLock(scriptMutex);
                std::scoped_lock infoLock(infoMutex);
                bgScriptStarted = false;
                state = result;
            }

            if (onScriptFinished) {
                try {
                    onScriptFinished();
                } catch (...){

                }
            }
        }
        //sleep for 1s
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}

