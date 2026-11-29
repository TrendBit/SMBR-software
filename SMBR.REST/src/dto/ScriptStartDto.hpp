#pragma once

#include "oatpp/macro/codegen.hpp"
#include "oatpp/Types.hpp"
#include "ScriptVariablesDto.hpp"

#include OATPP_CODEGEN_BEGIN(DTO)

class ScriptStartDto : public oatpp::DTO {
    DTO_INIT(ScriptStartDto, DTO)
    DTO_FIELD(ScriptVariablesDto, variables);
};

#include OATPP_CODEGEN_END(DTO)
