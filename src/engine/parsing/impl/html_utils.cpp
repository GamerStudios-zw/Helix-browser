#include "parsing/html_utils.h"

#include <algorithm>
#include <cstring>
#include <regex>
#include <string>
#include <utility>

namespace parsing {
namespace {

std::string DecodeEntities(std::string text) {
  const std::pair<const char*, const char*> entities[] = {
      {"&nbsp;", " "}, {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"},
      {"&quot;", "\""}, {"&#39;", "'"}};

  for (const auto& [entity, replacement] : entities) {
    std::string::size_type pos = 0;
    while ((pos = text.find(entity, pos)) != std::string::npos) {
      text.replace(pos, std::strlen(entity), replacement);
      pos += std::strlen(replacement);
    }
  }
  return text;
}

std::string CollapseWhitespace(std::string text) {
  std::regex ws_re("\\s+");
  text = std::regex_replace(text, ws_re, " ");

  const auto left = text.find_first_not_of(' ');
  if (left == std::string::npos) {
    return "";
  }
  const auto right = text.find_last_not_of(' ');
  return text.substr(left, (right - left) + 1);
}

} // namespace

std::string ExtractTitle(const std::string& html) {
  std::regex title_re("<title[^>]*>([\\s\\S]*?)</title>", std::regex::icase);
  std::smatch match;
  if (!std::regex_search(html, match, title_re) || match.size() < 2) {
    return "";
  }

  return CollapseWhitespace(DecodeEntities(match[1].str()));
}

std::string HtmlToText(const std::string& html) {
  std::string text = html;

  text = std::regex_replace(text, std::regex("<script[\\s\\S]*?</script>", std::regex::icase), " ");
  text = std::regex_replace(text, std::regex("<style[\\s\\S]*?</style>", std::regex::icase), " ");
  text = std::regex_replace(text, std::regex("<[^>]+>"), " ");

  return CollapseWhitespace(DecodeEntities(text));
}

} // namespace parsing
