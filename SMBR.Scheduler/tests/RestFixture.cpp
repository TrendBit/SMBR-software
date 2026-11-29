#include "TestSystem.hpp"
#include <SMBR/Scheduler.hpp>
#include <SMBR/Parser.hpp>
#include <SMBR/APIScheduler.hpp>
#include <SMBR/Exceptions.hpp>
#include "controllers/SchedulerController.hpp"
#include "controllers/RecipesController.hpp"
#include "oatpp/json/ObjectMapper.hpp"
#include "oatpp/network/tcp/server/ConnectionProvider.hpp"
#include "oatpp/network/Server.hpp"
#include "oatpp/web/server/HttpConnectionHandler.hpp"
#include <Poco/Logger.h>
#include <chrono>
#include <iostream>
#include <map>
#include <thread>

class MemoryRecipes final : public IRecipes {
public:
    std::vector<std::string> getRecipeNames() const override { return {}; }
    ScriptInfo getRecipeContent(const std::string & name) const override {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = recipes.find(name);
        if (it == recipes.end()) throw NotFoundException(name);
        auto result = it->second;
        result.variables = Parser::parseContent(name, result.content).variables();
        return result;
    }
    void reload() override {}
    void replaceRecipe(const ScriptInfo & script) override {
        std::lock_guard<std::mutex> lock(mutex);
        recipes[script.name] = script;
    }
    void deleteRecipe(const std::string & name) override {
        std::lock_guard<std::mutex> lock(mutex);
        recipes.erase(name);
    }
private:
    mutable std::mutex mutex;
    std::map<std::string, ScriptInfo> recipes;
};

void clientTest(int port) {
    APIScheduler client({"127.0.0.1", port});
    const std::string source = "arg $cycles 2\narg $delay 0\nmain:\n    loop $cycles\n        wait $delay\n";
    client.setScriptFromString({"client", source});
    const auto selected = client.getStatus();
    if (selected.name != "client" || selected.status != ScriptState::Ready) {
        throw std::runtime_error("C++ client lost selected script status");
    }
    if (client.getScript().variables != ScriptVariables{{"cycles", 2}, {"delay", 0}}) {
        throw std::runtime_error("C++ client lost defaults");
    }
    for (const auto & overrides : {ScriptVariables{{"cycles", 4}}, ScriptVariables{}}) {
        auto id = client.start(overrides);
        const auto expected = overrides.empty() ? 2 : 4;
        bool completed = false;
        for (int i = 0; i < 300; ++i) {
            auto info = client.getRuntimeInfo();
            if (info.processId == id && info.stopped && client.getStatus().status == ScriptState::Finished) {
                if (info.variables != ScriptVariables{{"cycles", expected}, {"delay", 0}} || info.finishMessage != "Successfully finished") {
                    throw std::runtime_error("C++ client lost effective values");
                }
                completed = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (!completed) throw std::runtime_error("C++ client run did not finish");
    }
}

int main(int argc, char ** argv) {
    oatpp::Environment::init();
    Poco::Logger::get("").setLevel(0);
    try {
        if (argc == 3 && std::string(argv[1]) == "--client") {
            clientTest(std::stoi(argv[2]));
            std::cout << "C++ API client variable tests passed\n";
        } else {
            const int port = std::stoi(argv[1]);
            auto module = std::make_shared<TestSystem>();
            auto scheduler = std::make_shared<Scheduler>(module);
            auto recipes = std::make_shared<MemoryRecipes>();
            auto mappers = std::make_shared<oatpp::web::mime::ContentMappers>();
            mappers->setDefaultMapper(std::make_shared<oatpp::json::ObjectMapper>());
            auto router = oatpp::web::server::HttpRouter::createShared();
            router->addController(std::make_shared<SchedulerController>(mappers, module, scheduler, recipes));
            router->addController(std::make_shared<RecipesController>(mappers, module, recipes));
            auto handler = oatpp::web::server::HttpConnectionHandler::createShared(router);
            auto provider = oatpp::network::tcp::server::ConnectionProvider::createShared(
                {"127.0.0.1", static_cast<v_uint16>(port), oatpp::network::Address::IP_4});
            oatpp::network::Server server(provider, handler);
            server.run();
        }
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        oatpp::Environment::destroy();
        return 1;
    }
    oatpp::Environment::destroy();
    return 0;
}
