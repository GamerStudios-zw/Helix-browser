#include "network/http_client.h"
#include <curl/curl.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>
#include <iostream>

namespace network {

// Minimal implementation that wraps libcurl easy+multi in a single-threaded worker.
// This is a skeleton for you to extend (timeouts, headers parsing, cookie policy, etc).

struct Task {
  Request req;
  CompletionCallback cb;
  ProgressCallback progress;
};

class LibcurlHttpClient : public HttpClient {
 public:
  LibcurlHttpClient();
  ~LibcurlHttpClient() override;

  void SendAsync(const Request& req,
                 CompletionCallback on_complete,
                 ProgressCallback on_progress = nullptr) override;

  Response SendSync(const Request& req) override;

  void SetCookieJarPath(const std::string& path) override;
  void ClearConnectionPool() override;
  void Shutdown() override;

 private:
  void WorkerLoop();
  std::thread worker_;
  std::mutex mu_;
  std::condition_variable cv_;
  std::queue<Task> q_;
  std::atomic_bool running_{true};

  std::string cookie_jar_;
};

// Simple write callback to collect response body
static size_t WriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
  std::string* s = static_cast<std::string*>(userdata);
  s->append(ptr, size * nmemb);
  return size * nmemb;
}

LibcurlHttpClient::LibcurlHttpClient() {
  curl_global_init(CURL_GLOBAL_DEFAULT);
  worker_ = std::thread(&LibcurlHttpClient::WorkerLoop, this);
}

LibcurlHttpClient::~LibcurlHttpClient() {
  Shutdown();
  curl_global_cleanup();
}

void LibcurlHttpClient::SendAsync(const Request& req,
                                  CompletionCallback on_complete,
                                  ProgressCallback on_progress) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    q_.push(Task{req, on_complete, on_progress});
  }
  cv_.notify_one();
}

Response LibcurlHttpClient::SendSync(const Request& req) {
  std::promise<Response> p;
  auto f = p.get_future();
  SendAsync(req, [&p](const Response& r){ p.set_value(r); }, nullptr);
  return f.get();
}

void LibcurlHttpClient::SetCookieJarPath(const std::string& path) {
  std::lock_guard<std::mutex> lk(mu_);
  cookie_jar_ = path;
}

void LibcurlHttpClient::ClearConnectionPool() {
  // Placeholder: integrate with curl share handle or reinitialize multi handle.
}

void LibcurlHttpClient::Shutdown() {
  if (!running_) return;
  running_ = false;
  cv_.notify_one();
  if (worker_.joinable()) worker_.join();
}

void LibcurlHttpClient::WorkerLoop() {
  while (running_) {
    Task task;
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [&]{ return !q_.empty() || !running_; });
      if (!running_ && q_.empty()) break;
      task = q_.front();
      q_.pop();
    }

    Response resp;
    CURL* easy = curl_easy_init();
    if (!easy) {
      resp.error = "curl_easy_init failed";
      if (task.cb) task.cb(resp);
      continue;
    }

    std::string response_body;
    curl_easy_setopt(easy, CURLOPT_URL, task.req.url.c_str());
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, &response_body);
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, task.req.allow_redirects ? 1L : 0L);
    curl_easy_setopt(easy, CURLOPT_TIMEOUT_MS, task.req.timeout_ms);
    if (!cookie_jar_.empty()) {
      curl_easy_setopt(easy, CURLOPT_COOKIEFILE, cookie_jar_.c_str());
      curl_easy_setopt(easy, CURLOPT_COOKIEJAR, cookie_jar_.c_str());
    }

    // TODO: set headers, method, body, progress func, SSL options, HTTP/2/3 options

    CURLcode code = curl_easy_perform(easy);
    if (code != CURLE_OK) {
      resp.error = curl_easy_strerror(code);
    } else {
      long http_code = 0;
      curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &http_code);
      resp.status_code = static_cast<int>(http_code);
      resp.body = response_body;
      // header parsing omitted for brevity
    }

    curl_easy_cleanup(easy);
    if (task.cb) {
      task.cb(resp);
    }
  }
}

std::unique_ptr<HttpClient> CreateLibcurlHttpClient() {
  return std::unique_ptr<HttpClient>(new LibcurlHttpClient());
}

} // namespace network
