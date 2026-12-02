#pragma once

#include "oatpp/web/server/interceptor/RequestInterceptor.hpp"
#include "oatpp/web/protocol/http/outgoing/BufferBody.hpp"
#include "oatpp/data/mapping/ObjectMapper.hpp"
#include "dto/MessageDto.hpp"
#include "SMBR/IScheduler.hpp"

#include <memory>
#include <set>
#include <string>
#include <utility>

/**
 * @class RecipeRunGuard
 * @brief Rejects device-restart requests while a recipe is running on the scheduler.
 */
class RecipeRunGuard : public oatpp::web::server::interceptor::RequestInterceptor {
private:
    typedef oatpp::web::protocol::http::outgoing::Response OutgoingResponse;
    typedef oatpp::web::protocol::http::Status Status;

    std::shared_ptr<IScheduler> m_scheduler;
    std::shared_ptr<oatpp::data::mapping::ObjectMapper> m_objectMapper;

    /**
     * @brief Brings the path to the form used in the checks below.
     */
    static std::string normalizePath(const std::string & path) {
        const std::string withoutQuery = path.substr(0, path.find('?'));
        std::string result = "/";
        for (char c : withoutQuery) {
            if (c != '/' || result.back() != '/') {
                result += c;
            }
        }
        if (result.size() > 1 && result.back() == '/') {
            result.pop_back();
        }
        return result;
    }

    /**
     * @brief Whether a POST to this path restarts the device or one of its services.
     */
    static bool isRestartPath(const std::string & path) {
        static const std::set<std::string> paths = {
            "/core/hostname",
            "/services/swupdate/update",
        };
        if (paths.count(path)) {
            return true;
        }

        // /services/{service}/{restart|stop|start|enable|disable}
        static const std::string prefix = "/services/";
        if (path.rfind(prefix, 0) != 0) {
            return false;
        }
        const std::string rest = path.substr(prefix.size());
        const auto slash = rest.find('/');
        if (slash == std::string::npos) {
            return false;
        }
        static const std::set<std::string> actions = {
            "restart", "stop", "start", "enable", "disable",
        };
        return actions.count(rest.substr(slash + 1)) > 0;
    }

    /**
     * @brief Whether the scheduler is queued, running, or still cleaning up a recipe.
     */
    static bool isSchedulerBusy(const IScheduler & scheduler) {
        const auto state = scheduler.getStatus().status;
        return state == ScriptState::Queued
            || state == ScriptState::Running
            || state == ScriptState::Stopping;
    }

public:
    RecipeRunGuard(std::shared_ptr<IScheduler> scheduler,
                   std::shared_ptr<oatpp::data::mapping::ObjectMapper> objectMapper)
        : m_scheduler(std::move(scheduler))
        , m_objectMapper(std::move(objectMapper))
    {}

    /**
     * @brief Returns nullptr to let the request through, or a 409 response to reject it.
     */
    std::shared_ptr<OutgoingResponse> intercept(const std::shared_ptr<IncomingRequest>& request) override {
        const auto & startingLine = request->getStartingLine();
        std::string method = startingLine.method.std_str();
        std::string path = normalizePath(startingLine.path.std_str());

        if (method != "POST" || !isRestartPath(path)) {
            return nullptr;
        }

        if (!isSchedulerBusy(*m_scheduler)) {
            return nullptr;
        }

        if (request->getHeader("Content-Length") || request->getHeader("Transfer-Encoding")) {
            request->readBodyToString();
        }

        auto error = MessageDto::createShared();
        error->message = "Cannot change device configuration or services while a recipe is running";
        auto response = OutgoingResponse::createShared(
            Status::CODE_409,
            oatpp::web::protocol::http::outgoing::BufferBody::createShared(m_objectMapper->writeToString(error))
        );
        response->putHeader("Content-Type", "application/json");
        response->putHeader("Access-Control-Allow-Origin", "*");
        return response;
    }
};
