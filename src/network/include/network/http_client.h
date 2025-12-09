#pragma once
#include <functional>
#include <string>
#include <map>
#include <memory>
#include <cstdint>

namespace network {

struct Response {
  int status_code = 0;
  std::map<std::string, std::string> headers;
  std::string body;
  std::string error; // non-empty on failure
};

struct Request {
  std::string method = "GET"; // GET, POST, PUT...
  std::string url;
  std::map<std::string, std::string> headers;
  std::string body;
  int timeout_ms = 30000;
  bool allow_redirects = true;
};

using ProgressCallback = std::function<void(int64_t downloaded, int64_t total)>;
using CompletionCallback = std::function<void(const Response&)>;

class HttpClient {
 public:
  virtual ~HttpClient() = default;

  // Async request on network thread; callback runs on caller's provided task runner.
  virtual void SendAsync(const Request& req,
                         CompletionCallback on_complete,
                         ProgressCallback on_progress = nullptr) = 0;

  // Synchronous convenience (calls async and waits) — use sparingly.
  virtual Response SendSync(const Request& req) = 0;

  // Control methods
  virtual void SetCookieJarPath(const std::string& path) = 0;
  virtual void ClearConnectionPool() = 0;
  virtual void Shutdown() = 0;
};

std::unique_ptr<HttpClient> CreateLibcurlHttpClient();

} // namespace network
