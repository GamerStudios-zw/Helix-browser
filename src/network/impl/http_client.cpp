#include "network/http_client.h"

#include <curl/curl.h>

#include <algorithm>
#include <condition_variable>
#include <cctype>
#include <future>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

namespace network {
namespace {

struct Task {
  Request req;
  CompletionCallback cb;
  ProgressCallback progress;
};

struct ProgressContext {
  ProgressCallback callback;
};

static std::string ToUpper(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  return value;
}

static std::string Trim(std::string value) {
  const auto begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return "";
  }

  const auto end = value.find_last_not_of(" \t\r\n");
  return value.substr(begin, (end - begin) + 1);
}

static size_t WriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
  const auto bytes = size * nmemb;
  auto* body = static_cast<std::string*>(userdata);
  body->append(ptr, bytes);
  return bytes;
}

static size_t HeaderCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
  const auto bytes = size * nmemb;
  auto* headers = static_cast<std::map<std::string, std::string>*>(userdata);
  std::string line(ptr, bytes);

  const auto sep = line.find(':');
  if (sep == std::string::npos) {
    return bytes;
  }

  const std::string key = Trim(line.substr(0, sep));
  const std::string value = Trim(line.substr(sep + 1));
  if (!key.empty()) {
    (*headers)[key] = value;
  }

  return bytes;
}

static int ProgressCallbackBridge(void* clientp,
                                  curl_off_t dltotal,
                                  curl_off_t dlnow,
                                  curl_off_t /*ultotal*/,
                                  curl_off_t /*ulnow*/) {
  auto* context = static_cast<ProgressContext*>(clientp);
  if (context == nullptr || !context->callback) {
    return 0;
  }

  context->callback(static_cast<int64_t>(dlnow), static_cast<int64_t>(dltotal));
  return 0;
}

} // namespace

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
  bool running_ = true;
  std::string cookie_jar_;
};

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
  bool is_running = false;
  {
    std::lock_guard<std::mutex> lk(mu_);
    is_running = running_;
    if (is_running) {
      q_.push(Task{req, on_complete, on_progress});
    }
  }

  if (!is_running) {
    if (on_complete) {
      Response response;
      response.error = "HttpClient is shut down";
      on_complete(response);
    }
    return;
  }

  cv_.notify_one();
}

Response LibcurlHttpClient::SendSync(const Request& req) {
  std::promise<Response> promise;
  auto future = promise.get_future();

  SendAsync(req, [&promise](const Response& response) { promise.set_value(response); }, nullptr);

  return future.get();
}

void LibcurlHttpClient::SetCookieJarPath(const std::string& path) {
  std::lock_guard<std::mutex> lk(mu_);
  cookie_jar_ = path;
}

void LibcurlHttpClient::ClearConnectionPool() {
  // No persistent pool in this simple easy-handle-per-request implementation.
}

void LibcurlHttpClient::Shutdown() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (!running_) {
      return;
    }
    running_ = false;
  }

  cv_.notify_one();
  if (worker_.joinable()) {
    worker_.join();
  }
}

void LibcurlHttpClient::WorkerLoop() {
  while (true) {
    Task task;
    std::string cookie_jar;

    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [&] { return !q_.empty() || !running_; });

      if (!running_ && q_.empty()) {
        break;
      }

      task = q_.front();
      q_.pop();
      cookie_jar = cookie_jar_;
    }

    Response response;
    CURL* easy = curl_easy_init();
    if (easy == nullptr) {
      response.error = "curl_easy_init failed";
      if (task.cb) {
        task.cb(response);
      }
      continue;
    }

    std::string body;
    struct curl_slist* header_list = nullptr;

    curl_easy_setopt(easy, CURLOPT_URL, task.req.url.c_str());
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, HeaderCallback);
    curl_easy_setopt(easy, CURLOPT_HEADERDATA, &response.headers);
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, task.req.allow_redirects ? 1L : 0L);
    curl_easy_setopt(easy, CURLOPT_TIMEOUT_MS, static_cast<long>(task.req.timeout_ms));

    if (!cookie_jar.empty()) {
      curl_easy_setopt(easy, CURLOPT_COOKIEFILE, cookie_jar.c_str());
      curl_easy_setopt(easy, CURLOPT_COOKIEJAR, cookie_jar.c_str());
    }

    const std::string method = ToUpper(task.req.method.empty() ? "GET" : task.req.method);
    if (method == "HEAD") {
      curl_easy_setopt(easy, CURLOPT_NOBODY, 1L);
    } else if (method == "POST") {
      curl_easy_setopt(easy, CURLOPT_POST, 1L);
    } else if (method != "GET") {
      curl_easy_setopt(easy, CURLOPT_CUSTOMREQUEST, method.c_str());
    }

    if (!task.req.body.empty()) {
      curl_easy_setopt(easy, CURLOPT_POSTFIELDS, task.req.body.c_str());
      curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE, static_cast<long>(task.req.body.size()));
    }

    for (const auto& [key, value] : task.req.headers) {
      const std::string header = key + ": " + value;
      header_list = curl_slist_append(header_list, header.c_str());
    }
    if (header_list != nullptr) {
      curl_easy_setopt(easy, CURLOPT_HTTPHEADER, header_list);
    }

    ProgressContext progress_context{task.progress};
    if (task.progress) {
      curl_easy_setopt(easy, CURLOPT_NOPROGRESS, 0L);
      curl_easy_setopt(easy, CURLOPT_XFERINFOFUNCTION, ProgressCallbackBridge);
      curl_easy_setopt(easy, CURLOPT_XFERINFODATA, &progress_context);
    }

    const CURLcode code = curl_easy_perform(easy);
    if (code != CURLE_OK) {
      response.error = curl_easy_strerror(code);
    } else {
      long http_code = 0;
      curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &http_code);
      response.status_code = static_cast<int>(http_code);
      response.body = body;
    }

    if (header_list != nullptr) {
      curl_slist_free_all(header_list);
    }
    curl_easy_cleanup(easy);

    if (task.cb) {
      task.cb(response);
    }
  }
}

std::unique_ptr<HttpClient> CreateLibcurlHttpClient() {
  return std::unique_ptr<HttpClient>(new LibcurlHttpClient());
}

} // namespace network
