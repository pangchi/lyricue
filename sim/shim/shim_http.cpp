// Lyricue PC simulator: HTTPClient on top of libcurl (with demo-mode mock)
#include <HTTPClient.h>
#include <curl/curl.h>
#include <algorithm>
#include "../sim.h"

static size_t onBody(char* p, size_t sz, size_t n, void* ud) {
  static_cast<std::string*>(ud)->append(p, sz * n);
  return sz * n;
}

static std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
  return s;
}

struct HeaderCtx { std::map<std::string, std::string>* out; };
static size_t onHeader(char* p, size_t sz, size_t n, void* ud) {
  std::string line(p, sz * n);
  auto colon = line.find(':');
  if (colon != std::string::npos) {
    std::string k = lower(line.substr(0, colon));
    std::string v = line.substr(colon + 1);
    while (!v.empty() && (v.front() == ' ')) v.erase(0, 1);
    while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
    (*static_cast<HeaderCtx*>(ud)->out)[k] = v;
  }
  return sz * n;
}

int HTTPClient::perform(const char* method, const std::string& payload) {
  body_.clear();
  err_.clear();
  respHeaders_.clear();

  if (g_sim.demo) {
    int code = 0;
    if (demo::handle(method, url_, code, body_)) return code;
    if (g_sim.offline) { err_ = "offline mode"; return -1; }
  }

  CURL* c = curl_easy_init();
  if (!c) { err_ = "curl init failed"; return -1; }
  curl_easy_setopt(c, CURLOPT_URL, url_.c_str());
  curl_easy_setopt(c, CURLOPT_USERAGENT, ua_.c_str());
  curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, timeoutMs_);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, onBody);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &body_);
  HeaderCtx hc{&respHeaders_};
  curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, onHeader);
  curl_easy_setopt(c, CURLOPT_HEADERDATA, &hc);
  if (strcmp(method, "POST") == 0) {
    curl_easy_setopt(c, CURLOPT_POST, 1L);
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, payload.c_str());
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)payload.size());
  }
  struct curl_slist* hl = nullptr;
  for (auto& h : reqHeaders_) hl = curl_slist_append(hl, (h.first + ": " + h.second).c_str());
  if (hl) curl_easy_setopt(c, CURLOPT_HTTPHEADER, hl);

  CURLcode rc = curl_easy_perform(c);
  long status = 0;
  if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
  else err_ = curl_easy_strerror(rc);
  curl_slist_free_all(hl);
  curl_easy_cleanup(c);
  reqHeaders_.clear();
  return rc == CURLE_OK ? (int)status : -1;
}

String HTTPClient::header(const char* k) {
  auto it = respHeaders_.find(lower(k));
  return it == respHeaders_.end() ? String() : String(it->second);
}

String HTTPClient::errorToString(int) { return err_.empty() ? String("connection failed") : String(err_); }
