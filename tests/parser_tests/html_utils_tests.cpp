#include "parsing/html_utils.h"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void AssertEq(const std::string& expected, const std::string& actual, const char* label) {
  if (expected != actual) {
    std::cerr << "FAIL [" << label << "] expected='" << expected << "' actual='" << actual << "'\n";
    std::exit(1);
  }
}

} // namespace

int main() {
  {
    const std::string html = "<html><head><title>Helix &amp; Browser</title></head></html>";
    AssertEq("Helix & Browser", parsing::ExtractTitle(html), "extract_title_decodes_entity");
  }

  {
    const std::string html = "<html><body><h1>Hello</h1><script>ignore()</script><p>world</p></body></html>";
    AssertEq("Hello world", parsing::HtmlToText(html), "html_to_text_strips_tags_and_script");
  }

  {
    const std::string html = "<html><head></head><body>No title</body></html>";
    AssertEq("", parsing::ExtractTitle(html), "extract_title_missing");
  }

  std::cout << "All parser tests passed\n";
  return 0;
}