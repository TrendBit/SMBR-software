#include <SMBR/Parser.hpp>
#include <SMBR/Interpreter.hpp>
#include <SMBR/Exceptions.hpp>
#include "ModuleCommands.hpp"
#include <Poco/Logger.h>
#include <Poco/NumberParser.h>
#include <iostream>
#include <limits>

void require(bool condition, const std::string & message) {
    if (!condition) throw std::runtime_error(message);
}

std::vector<std::string> run(const std::string & source, const ScriptVariables & overrides) {
    auto script = Parser::parseContent("strings", source);
    auto context = std::make_shared<ParseContext>(script, overrides);
    auto command = Interpreter::build(script.getNamedBlock("main"), context);
    auto stack = std::make_shared<Stack>([](const Stack::Data &) {});
    auto runtime = std::make_shared<RunContext>(stack, nullptr);
    std::vector<std::string> output;
    runtime->printCb = [&](const std::string & text) { output.push_back(text); };
    command->run(runtime);
    return output;
}

int main() {
    try {
        Poco::Logger::get("").setLevel(0);
        const ScriptVariables values{{"N", 5}, {"delay", 2.5}, {"_value", 0.1}, {"N2", 7}, {"negative", -3}};
        const std::vector<std::pair<std::string, std::string>> cases{
            {R"(print "This is $N times test print")", "This is 5 times test print"},
            {R"(print "N=$N, delay=$delay, value=$_value, negative=$negative")", "N=5, delay=2.5, value=0.1, negative=-3"},
            {R"(print "[$N][$N2]$N$delay")", "[5][7]52.5"},
            {R"(print "Keep \$N and \$missing literal")", "Keep $N and $missing literal"},
            {R"(print "A \\ backslash")", R"(A \ backslash)"},
            {R"(print "\\$N")", R"(\5)"},
            {R"(print "\\\$N")", R"(\$N)"},
            {R"(print "End\\")", R"(End\)"},
            {R"(print "He said \"# $N\"")", "He said \"# 5\""},
            {R"(print "  $N  spaces  ")", "  5  spaces  "},
            {R"(print  plain   $N   text)", "plain 5 text"},
            {R"(print "")", ""},
            {"print", ""},
        };
        for (const auto & [source, expected] : cases) {
            const auto actual = ScriptLine(42, source).argAsText(values);
            require(actual == expected, source + ": expected [" + expected + "], got [" + actual + "]");
        }
        auto display = Scripting::Display().parse(ScriptLine(3, R"(display "N=$N, \$ and \\")"), values);
        require(display.message == "N=5, $ and \\", "Display did not expand the same text syntax");
        require(Scripting::Display().parse(ScriptLine(3, "display"), values).message.empty(), "Display clearing changed");

        const auto precise = 1.2345678901234567;
        const auto rendered = ScriptLine(1, R"(print "$value")").argAsText({{"value", precise}});
        require(Poco::NumberParser::parseFloat(rendered) == precise, "String expansion lost double precision");

        for (const auto & invalid : {
            R"(print "$missing")", R"(display "$missing")", R"(print "$n")",
            R"(print "$N_suffix")", R"(print "${N}")", R"(print "$5")", R"(print "$")",
            R"(print "bad\q")", R"(print "open)", R"(print trailing\)"
        }) {
            bool rejected = false;
            try { ScriptLine(42, invalid).argAsText(values); }
            catch (const ArgumentException & e) {
                const std::string message = e.what();
                require(message.find("line 42") != std::string::npos, message);
                require(message.find(invalid[0] == 'd' ? "display" : "print") != std::string::npos, message);
                rejected = true;
            }
            require(rejected, std::string("Accepted invalid string: ") + invalid);
        }

        const std::string source = R"recipe(arg $N 3
main:
    loop $N
        report
report:
    print "This is $N times test print"
)recipe";
        auto defaults = run(source, {});
        auto overridden = run(source, {{"N", 5}});
        require(defaults == std::vector<std::string>(3, "This is 3 times test print"), "Default string expansion failed");
        require(overridden == std::vector<std::string>(5, "This is 5 times test print"), "Override string expansion failed");

        const auto escaped = run(R"recipe(arg $N 5
main:
    print "He said \"# $N\"; literal=\$unknown; slash=\\" # $ignored
    print \"literal quotes\" # $ignored
)recipe", {});
        require(escaped == std::vector<std::string>{"He said \"# 5\"; literal=$unknown; slash=\\", "\"literal quotes\""}, "Escapes and comments interfered");
        std::cout << "Scheduler string tests passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
