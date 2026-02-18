#pragma once

#include <string>

namespace parsing {

// Extracts the first <title>...</title> content. Returns empty string when not found.
std::string ExtractTitle(const std::string& html);

// Best-effort conversion to visible text for terminal previews.
std::string HtmlToText(const std::string& html);

} // namespace parsing