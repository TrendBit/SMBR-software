#include "BasicCommands.hpp"
#include <SMBR/Exceptions.hpp>
#include "SMBR/CallAtStartup.hpp"
#include <Poco/Thread.h>
#include <Poco/String.h>
#include <iostream>

NestedBlockCommand::NestedBlockCommand(Block::Ptr block, ParseContext::Ptr pctx){
    pctx->stackDepth++;

    if (pctx->stackDepth > 100) {
        throw std::runtime_error("Command '" + block->line.command() + "' - stack overflow (infinite recursion?)");
    }

    for (auto & nestedBlock : block->nestedBlocks) {
        commands.push_back(Interpreter::build(nestedBlock, pctx));
    }
    if (!block->nestedBlocks.empty()) {
        firstLine = block->nestedBlocks.front()->line.lineNumber();
    }
    pctx->stackDepth--;
}

void NestedBlockCommand::run(RunContext::Ptr rctx){
    rctx->checkRunning();

    if (commands.empty()) return;

    rctx->stack->push(firstLine);

    int cmds = commands.size();   
    int counter = 0;
    LTRACE("Scheduler") << "Sch run " << name() << LE;
    for (auto & cmd : commands) {
        rctx->checkRunning();
        LTRACE("Scheduler") << "Sch run " << name() << " " << "cmd " << ++counter << "/" << cmds << LE;
        cmd->run(rctx);
        LTRACE("Scheduler") << "Sch run " << name() << " " << "cmd " << counter << "/" << cmds << LE;
    }
    LTRACE("Scheduler") << "Sch run " << name() << " done" << LE;
    rctx->stack->pop();
}

LoopCommand::LoopCommand(Block::Ptr loopBlock, ParseContext::Ptr pctx){
    line = loopBlock->line.lineNumber();
    infinity = loopBlock->line.args() == 0;
    if (!infinity){
        repeat = loopBlock->line.argAsInt(0, 0, 1000000, pctx->variables);
    }
    
    nested = std::make_shared<NestedBlockCommand>(loopBlock, pctx);
}
void LoopCommand::run(RunContext::Ptr rctx) {
    LTRACE("Scheduler") << "Sch run " << name() << LE;
    rctx->stack->push(line);

    if (infinity){
        while (true) {
            rctx->checkRunning();
            nested->run(rctx);
        }
    } else {
        for (int i = 0; i < repeat; i++) {
            LTRACE("Scheduler") << "Sch run " << name() << " " << "iteration " << i+1 << "/" << repeat << LE;
            rctx->checkRunning();
            nested->run(rctx);
            LTRACE("Scheduler") << "Sch run " << name() << " " << "iteration " << i+1 << "/" << repeat << " done" << LE;
        }
    }

    rctx->stack->pop();
}

NamedBlockCommand::NamedBlockCommand(std::string name, ParseContext::Ptr pctx) : n(name){
    auto block = pctx->script.getNamedBlock(name);
    line = block->line.lineNumber();
    nested = std::make_shared<NestedBlockCommand>(block, pctx);
}
void NamedBlockCommand::run(RunContext::Ptr rctx) {
    LTRACE("Scheduler") << "Sch run " << name() << LE;
    rctx->stack->push(line);
    nested->run(rctx);
    rctx->stack->pop();
}


WaitCommand::WaitCommand(Block::Ptr block, ParseContext::Ptr pctx){
    line = block->line.lineNumber();
    timeMs = static_cast<long>(block->line.argAsDouble(0, 0, 24*3600, pctx->variables) * 1000);
}

void WaitCommand::run(RunContext::Ptr rctx){
    LTRACE("Scheduler") << "Sch run " << name() << LE;
    rctx->stack->updateTop(line);

    long remainingSleep = timeMs;
    while (remainingSleep > 0) {
        rctx->checkRunning();
        long sleepTime = std::min(remainingSleep, 1000L);
        Poco::Thread::sleep(static_cast<int>(sleepTime));
        remainingSleep -= sleepTime;
    }
}

PrintCommand::PrintCommand(Block::Ptr block, ParseContext::Ptr pctx){
    line = block->line.lineNumber();
    content = block->line.argAsText(pctx->variables);
}

void PrintCommand::run(RunContext::Ptr rctx){
    LTRACE("Scheduler") << "Sch run " << name() << LE;
    rctx->stack->updateTop(line);
    std::cout << "PRINT: " << content << std::endl;
    if (rctx->printCb) {
        rctx->printCb(content);
    }
}

EventCommand::EventCommand(Block::Ptr block, ParseContext::Ptr pctx)
    : line(block->line.lineNumber()) {
    if (block->line.noArgs()) {
        throw ArgumentException("Missing message for 'event' in line " + std::to_string(line));
    }
    content = block->line.argAsText(pctx->variables);
}

void EventCommand::run(RunContext::Ptr rctx) {
    LTRACE("Scheduler") << "Sch run " << name() << LE;
    rctx->stack->updateTop(line);
    if (!rctx->module) {
        throw std::runtime_error("Module is null");
    }
    rctx->module->reporting()->reportEvent({"Scheduler", content});
}

void registerBasicBlocks(CommandFactory & f){
    {
        CommandInfo info(
            "event",
            {{"message", "Event text to send to the configured report channels"}},
            "Raise an asynchronous report event with source Scheduler. Expands declared $name arguments and supports the same escapes as print. If no report channels are configured, the event is discarded."
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<EventCommand>(block, ctx);
        });
    }
    {
        CommandInfo info(
            "loop",
            {{"times", "Number of times to loop - infinity if not specified", false}},
            "Repeats the indented block of commands for the given number of iterations."
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<LoopCommand>(block, ctx);
        });
    }
    {
        CommandInfo info(
            "wait",
            {{"seconds", "Time to wait in seconds"}},
            "Pauses execution for a specified time."
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<WaitCommand>(block, ctx);
        });
    }
    {
        CommandInfo info(
            "print",
            {{"content", "Text to append to script output"}},
            "Print text to script output, expanding declared $name arguments."
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<PrintCommand>(block, ctx);
        });
    }
}




