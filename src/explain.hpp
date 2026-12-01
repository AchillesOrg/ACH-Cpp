#pragma once

#include <string>

namespace ach {

struct ExplainResult {
    bool ok = true;
    std::string report;
};

ExplainResult explain_source(const std::string& source, const std::string& filename = "<input>");

} // namespace ach
