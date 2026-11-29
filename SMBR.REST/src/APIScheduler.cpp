#include "SMBR/APIScheduler.hpp"
#include "dto/ScriptDto.hpp"
#include "dto/ScriptContentDto.hpp"
#include "dto/ScriptRuntimeInfoDto.hpp"
#include "dto/ScriptStartDto.hpp"
#include "dto/ScriptStatusDto.hpp"

#include "APIClientImpl.hpp"
#include <fstream>

#include <Poco/Path.h>



APIScheduler::APIScheduler(APIClientParams params)
    : impl(std::make_shared<APIClientImpl>(params))
{}

APIScheduler::~APIScheduler() {}

static void checkResponse(int code, std::string description, const std::string & message) {
    throw std::runtime_error("Error: " + std::to_string(code) + " " + description + " - " + message);
}
static void checkResponse(std::shared_ptr<oatpp::web::protocol::http::incoming::Response> response){
    if (response->getStatusCode() != 200) {
        checkResponse(response->getStatusCode(), response->getStatusDescription(), response->readBodyToString()->c_str());
    }
    
}

unsigned long long APIScheduler::start(const ScriptVariables & variables) {
    auto body = ScriptStartDto::createShared();
    body->variables = scriptVariablesToDto(variables);
    auto response = impl->client()->startScheduler(body);
    checkResponse(response);

    auto processIdDto = response->readBodyToDto<oatpp::Object<ScriptProcessIdDto>>(impl->objectMapper());
    return processIdDto->processId;
}

void APIScheduler::stop() {
    auto response = impl->client()->stopScheduler();
    checkResponse(response);
}

void APIScheduler::setScriptFromString(const ScriptInfo & info) {
    auto scriptContentDto = ScriptContentDto::createShared();
    scriptContentDto->content = info.content;
    auto response1 = impl->client()->replaceRecipe(info.name, scriptContentDto);
    checkResponse(response1);
    auto response2 = impl->client()->selectRecipe(info.name);
    checkResponse(response2);
}

void APIScheduler::setScriptFromFile(const std::string & filename) {
    //read complete file into string
    std::ifstream file(filename);
    if (!file) {
        throw std::runtime_error("Cannot open file " + filename);
    }
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();

    std::string baseName = Poco::Path(filename).getBaseName();

    setScriptFromString({baseName, content});
}

ScriptInfo APIScheduler::getScript() const {

    auto response = impl->client()->getRecipe();

    checkResponse(response);

    auto scriptDto = response->readBodyToDto<oatpp::Object<ScriptDto>>(impl->objectMapper());
    ScriptInfo si;
    si.name = scriptDto->name; 
    si.content = scriptDto->content;
    si.variables = scriptVariablesFromDto(scriptDto->variables);
    return si;

}

ScriptStatus APIScheduler::getStatus() const {
    auto response = impl->client()->getSchedulerStatus();
    checkResponse(response);
    auto status = response->readBodyToDto<oatpp::Object<ScriptStatusDto>>(impl->objectMapper());
    if (!status || !status->name || !status->status) {
        throw std::runtime_error("Invalid scheduler status response");
    }
    return {*status->name, static_cast<ScriptState>(*status->status)};
}

RuntimeInfo APIScheduler::getRuntimeInfo() const {
    
    auto response = impl->client()->getSchedulerInfo();

    checkResponse(response);

    //auto runtimeInfoDto = response->readBodyToDto<ScriptRuntimeInfoDto>(impl->objectMapper());
    auto runtimeInfoDto = response->readBodyToDto<oatpp::Object<ScriptRuntimeInfoDto>>(impl->objectMapper());

    RuntimeInfo ri;
    ri.started = runtimeInfoDto->started;
    ri.stopped = runtimeInfoDto->stopped;
    ri.name = runtimeInfoDto->name;
    ri.finishMessage = runtimeInfoDto->finalMessage;
    ri.processId = runtimeInfoDto->processId;
    ri.variables = scriptVariablesFromDto(runtimeInfoDto->variables);

    for (auto it = runtimeInfoDto->stack->begin(); it != runtimeInfoDto->stack->end(); it++) {
        ri.stack.push_back(*it);
    }

    for (auto it = runtimeInfoDto->output->begin(); it != runtimeInfoDto->output->end(); it++) {
        OutputLine o;
        o.message = *it;
        ri.output.push_back(o);
        //ri.output.push_back(*it);
    }

    /*runtimeInfoDto->output->forEach([&ri](const ScriptOutputLineDto & data){
        ri.output.push_back(data.message);
    });*/
    return ri;

    
}


