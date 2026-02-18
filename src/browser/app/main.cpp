#include "network/http_client.h"
#include "parsing/html_utils.h"

#include <algorithm>
#include <iostream>
#include <memory>
#include <string>

namespace {

std::string Clip(const std::string& input, std::size_t max_len) {
  if (input.size() <= max_len) {
    return input;
  }
  return input.substr(0, max_len) + "...";
}

void PrintUsage() {
  std::cout << "Usage: helix_browser <url> [--timeout-ms N]\n";
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    PrintUsage();
    return 1;
  }

  network::Request req;
  req.url = argv[1];
  req.method = "GET";
  req.headers["User-Agent"] = "HelixBrowser/0.1";

  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--timeout-ms" && i + 1 < argc) {
      req.timeout_ms = std::max(1, std::stoi(argv[++i]));
    }
  }

  std::unique_ptr<network::HttpClient> client = network::CreateLibcurlHttpClient();
  const network::Response response = client->SendSync(req);
  client->Shutdown();

  if (!response.error.empty()) {
    std::cerr << "Request failed: " << response.error << "\n";
    return 2;
  }

  const std::string title = parsing::ExtractTitle(response.body);
  const std::string text = parsing::HtmlToText(response.body);

  std::cout << "URL: " << req.url << "\n";
  std::cout << "Status: " << response.status_code << "\n";
  std::cout << "Title: " << (title.empty() ? "(none)" : title) << "\n";
  std::cout << "Body bytes: " << response.body.size() << "\n";
  std::cout << "Preview: " << Clip(text, 280) << "\n";

  return 0;
}