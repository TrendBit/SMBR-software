#pragma once

#include "oatpp/macro/codegen.hpp"
#include "oatpp/Types.hpp"

namespace dto {

#include OATPP_CODEGEN_BEGIN(DTO)

/**
 * @brief Color used for LED panel identification.
 */
ENUM(LedColorEnum, v_int32,
     VALUE(red, 0, "red"),
     VALUE(green, 1, "green"),
     VALUE(blue, 2, "blue"),
     VALUE(white, 3, "white"),
     VALUE(yellow, 4, "yellow"),
     VALUE(cyan, 5, "cyan"),
     VALUE(magenta, 6, "magenta"),
     VALUE(orange, 7, "orange"),
     VALUE(pink, 8, "pink"),
     VALUE(purple, 9, "purple"))

#include OATPP_CODEGEN_END(DTO)

}
