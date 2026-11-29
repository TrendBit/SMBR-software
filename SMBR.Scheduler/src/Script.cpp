#include "SMBR/Script.hpp"
#include "SMBR/Exceptions.hpp"
#include <stdexcept>
#include <Poco/String.h>
#include <Poco/NumberParser.h>
#include <Poco/Exception.h>
#include <sstream>
#include <cmath>
#include <iomanip>
#include <limits>


ScriptLine::ScriptLine(){

}

ScriptLine::ScriptLine(int ln, const std::string & lc) : lineNumber_(ln), lineContent_(lc) {
    std::istringstream iss(lineContent_);
    
    std::string token;
    while (iss >> token) {
        std::string tok = Poco::trim(token);
        if (!tok.empty()){
            tokens_.push_back(tok);
        }
    }
}

std::string ScriptLine::command() const { 
    if (tokens_.empty()){
        throw std::runtime_error("No tokens in line " + std::to_string(lineNumber_));
    }
    return tokens_[0];
}

std::string ScriptLine::arg(int argNumber) const {
    if (argNumber + 1 >= tokens_.size()) {
        throw ArgumentException("Not enough arguments for '" + command() + "' in line " + std::to_string(lineNumber_));
    }
    return tokens_[argNumber + 1];
}

double ScriptLine::argAsDouble(int argNumber, double minValue, double maxValue, const ScriptVariables & variables) const {
    const auto token = arg(argNumber);
    const auto location = " for '" + command() + "' in line " + std::to_string(lineNumber_);
    double value;
    if (!token.empty() && token.front() == '$') {
        const auto it = variables.find(token.substr(1));
        if (it == variables.end()) {
            throw ArgumentException("Undefined variable '" + token + "'" + location);
        }
        value = it->second;
    } else {
        try {
            value = Poco::NumberParser::parseFloat(token);
        } catch (const Poco::Exception &) {
            throw ArgumentException("Invalid numeric value '" + token + "'" + location);
        }
    }

    std::ostringstream description;
    description << std::setprecision(std::numeric_limits<double>::max_digits10)
                << "Value '" << token << "' (" << value << ")";
    if (!std::isfinite(value)) {
        throw ArgumentException(description.str() + " must be finite" + location);
    }
    if (value < minValue || value > maxValue) {
        throw ArgumentException(description.str() + " out of range [" + std::to_string(minValue) + ", " + std::to_string(maxValue) + "]" + location);
    }
    return value;
}

float ScriptLine::argAsFloat(int argNumber, float minValue, float maxValue, const ScriptVariables & variables) const {
    return static_cast<float>(argAsDouble(argNumber, minValue, maxValue, variables));
}

int ScriptLine::argAsInt(int argNumber, int minValue, int maxValue, const ScriptVariables & variables) const {
    const auto value = argAsDouble(argNumber, minValue, maxValue, variables);
    if (std::trunc(value) != value) {
        throw ArgumentException("Value '" + arg(argNumber) + "' (" + std::to_string(value) + ") must be an integer for '" + command() + "' in line " + std::to_string(lineNumber_));
    }
    return static_cast<int>(value);
}

bool ScriptLine::empty() const {
    return tokens_.empty();   
}

bool ScriptLine::noArgs() const {
    return tokens_.size() <= 1;
}
int ScriptLine::args() const {
    return tokens_.size() - 1;
}

int ScriptLine::lineNumber() const {
    return lineNumber_;
}

void Script::addNamedBlock(const std::string & name, std::shared_ptr<Block> block){
    blocks[name] = block;
}


std::shared_ptr<Block> Script::getNamedBlock(const std::string & name) const {
    auto it = blocks.find(name);
    if (it == blocks.end()){
        throw ArgumentException("Block " + name + " not found");
    }
    return it->second;
}

std::vector <std::string> Script::lines() const {
    return lines_;
}
void Script::addLine(const std::string & line){
    lines_.push_back(line);
}

std::set <std::string> Script::blockNames() const {
    std::set <std::string> names;
    for (auto & block : blocks){
        names.insert(block.first);
    }
    return names;
}

std::string Script::serialize() const {
    std::stringstream out;
    // Index zero holds the script name, allowing source lines to use 1-based indices.
    for (size_t i = 1; i < lines_.size(); ++i){
        out << lines_[i] << std::endl;
    }
    return out.str();
}

void Script::addVariable(const std::string & name, double defaultValue) {
    if (!variables_.emplace(name, defaultValue).second) {
        throw ArgumentException("Duplicate variable '$" + name + "'");
    }
}

const ScriptVariables & Script::variables() const {
    return variables_;
}

ScriptVariables Script::resolveVariables(const ScriptVariables & overrides) const {
    auto result = variables_;
    for (const auto & [name, value] : overrides) {
        auto it = result.find(name);
        if (it == result.end()) {
            throw ArgumentException("Unknown variable override '" + name + "' (use declared names without '$')");
        }
        if (!std::isfinite(value)) {
            throw ArgumentException("Variable '$" + name + "' must be finite");
        }
        it->second = value;
    }
    return result;
}

