#pragma once

#include "oatpp/macro/codegen.hpp"
#include "oatpp/Types.hpp"
#include "SMBR/IScheduler.hpp"

namespace dto {

#include OATPP_CODEGEN_BEGIN(DTO)

ENUM(ScriptStateEnum, v_int32,
     VALUE(NoScript, static_cast<v_int32>(ScriptState::NoScript), "NoScript"),
     VALUE(Ready, static_cast<v_int32>(ScriptState::Ready), "Ready"),
     VALUE(Queued, static_cast<v_int32>(ScriptState::Queued), "Queued"),
     VALUE(Running, static_cast<v_int32>(ScriptState::Running), "Running"),
     VALUE(Stopping, static_cast<v_int32>(ScriptState::Stopping), "Stopping"),
     VALUE(Finished, static_cast<v_int32>(ScriptState::Finished), "Finished"),
     VALUE(Stopped, static_cast<v_int32>(ScriptState::Stopped), "Stopped"),
     VALUE(Failed, static_cast<v_int32>(ScriptState::Failed), "Failed"))

#include OATPP_CODEGEN_END(DTO)

}

#include OATPP_CODEGEN_BEGIN(DTO)

class ScriptStatusDto : public oatpp::DTO {
    DTO_INIT(ScriptStatusDto, DTO)

    DTO_FIELD(String, name);
    DTO_FIELD(Enum<dto::ScriptStateEnum>::AsString, status);
};

#include OATPP_CODEGEN_END(DTO)
