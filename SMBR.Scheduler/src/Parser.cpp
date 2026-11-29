#include "SMBR/Parser.hpp"
#include "SMBR/Exceptions.hpp"
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <stack>
#include <memory>
#include <list>
#include <iostream>
#include <Poco/String.h>
#include <limits>
#include <regex>

namespace {
    std::string withoutComment(const std::string & line) {
        char quote = 0;
        bool escaped = false;
        for (size_t i = 0; i < line.size(); ++i) {
            const char c = line[i];
            if (escaped) {
                escaped = false;
            } else if (quote && c == '\\') {
                escaped = true;
            } else if (quote && c == quote) {
                quote = 0;
            } else if (!quote && (c == '"' || c == '\'')) {
                quote = c;
            } else if (!quote && c == '#') {
                return line.substr(0, i);
            }
        }
        return line;
    }
}


Script Parser::parseContent(std::string name, const std::string & content){
    std::istringstream iss(content);
    return parseStream(name, iss);
}

Script Parser::parseFile(const std::string & scriptFile){
    
    std::ifstream file(scriptFile);
    if (!file) {
        throw std::runtime_error("Cannot open file " + scriptFile);
    }
    return parseStream(scriptFile, file);
}

Script Parser::parseStream(std::string name, std::istream & s){
    std::string line;
    int lineNumber = 0;

    std::list <Block::Ptr> blockStack;

    Script script;
    script.addLine(name);
    bool namedBlockSeen = false;

    while (getline(s, line)) {
        lineNumber++;
        
        script.addLine(line);
        line = Poco::trimRight(withoutComment(line));

        std::string trimmedLine = Poco::trim(line);

        if (trimmedLine.empty()) continue;

        int indent = 0;
        while (indent < line.size() && line[indent] == ' ') indent++;

        //std::cout << "line: " << lineNumber << " indent: " << indent << " blockStack: " << blockStack.size() << " content: " << line << std::endl;

        const ScriptLine parsedLine(lineNumber, trimmedLine);
        if (parsedLine.command() == "arg") {
            if (indent != 0 || namedBlockSeen) {
                throw ArgumentException("Variable declarations must precede all named blocks at indentation 0, in line " + std::to_string(lineNumber));
            }
            if (parsedLine.args() != 2) {
                throw ArgumentException("Expected 'arg $name default_value' in line " + std::to_string(lineNumber));
            }
            static const std::regex variableName("\\$[A-Za-z_][A-Za-z0-9_]*");
            const auto variable = parsedLine.arg(0);
            if (!std::regex_match(variable, variableName)) {
                throw ArgumentException("Invalid variable name '" + variable + "' in line " + std::to_string(lineNumber));
            }
            if (parsedLine.arg(1).front() == '$') {
                throw ArgumentException("Variable defaults must be numeric literals in line " + std::to_string(lineNumber));
            }
            const auto value = parsedLine.argAsDouble(1, -std::numeric_limits<double>::max(), std::numeric_limits<double>::max());
            try {
                script.addVariable(variable.substr(1), value);
            } catch (const ArgumentException & e) {
                throw ArgumentException(std::string(e.what()) + " in line " + std::to_string(lineNumber));
            }
        } else if (line.back() == ':' && indent == 0) { // Block definition
            namedBlockSeen = true;
            
            std::string name = line.substr(0, line.size() - 1);

            //std::cout << "Block definition " << name << std::endl;

            Block::Ptr namedBlock = std::make_shared<Block>();
            namedBlock->line = ScriptLine(lineNumber, name);
            namedBlock->indent = indent;
        
            blockStack.clear();
            blockStack.push_back(namedBlock);

            script.addNamedBlock(name, namedBlock);

        } else if (!blockStack.empty()) {
            Block::Ptr lastBlock = blockStack.back();
            if (indent == lastBlock->indent + 4) { 
                // Nested block
                Block::Ptr nestedBlock = std::make_shared<Block>();
                nestedBlock->line = ScriptLine(lineNumber, line.substr(indent));
                nestedBlock->indent = indent;
                lastBlock->nestedBlocks.push_back(nestedBlock);
                blockStack.push_back(nestedBlock);
            } else if (indent == lastBlock->indent) {
                if (blockStack.size() < 2){
                    throw ArgumentException("Syntax error on line " + std::to_string(lineNumber) + ": Incorrect indentation A.");
                }

                //why pop is here
                blockStack.pop_back();
                Block::Ptr parentBlock = blockStack.back();
                Block::Ptr nestedBlock = std::make_shared<Block>();
                nestedBlock->line = ScriptLine(lineNumber, line.substr(indent));
                nestedBlock->indent = indent;
                parentBlock->nestedBlocks.push_back(nestedBlock);

                blockStack.push_back(nestedBlock);
            } else if (indent < lastBlock->indent) {
                while (!blockStack.empty() && indent <= blockStack.back()->indent) {
                    blockStack.pop_back();
                }
                if (blockStack.empty()) {
                    throw ArgumentException("Syntax error on line " + std::to_string(lineNumber) + ": Incorrect indentation B.");
                }
                Block::Ptr parentBlock = blockStack.back();
                Block::Ptr siblingBlock = std::make_shared<Block>();
                siblingBlock->line = ScriptLine(lineNumber, line.substr(indent));
                siblingBlock->indent = indent;
                parentBlock->nestedBlocks.push_back(siblingBlock);
                blockStack.push_back(siblingBlock);
            } else {
                throw ArgumentException("Syntax error on line " + std::to_string(lineNumber) + ": Incorrect indentation " + std::to_string(indent) + " lastBlock: " + std::to_string(lastBlock->indent));
            }
        } else {
            throw ArgumentException("Syntax error on line " + std::to_string(lineNumber) + ": Command outside of any block.");
        }
    }
    return script;
}


