#pragma once

#include "ast.hpp"
#include <string>

namespace ach {

class CppCodegen {
public:
    std::string emit(const Program& prog);
};

} // namespace ach
