// Lyricue PC simulator: tiny blocking-per-request HTTP server for the portal
#include <WebServer.h>
#include <base64.h>
#include <string>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET sock_t;
  #define CLOSESOCK closesocket
  static void setNonBlocking(sock_t s, bool nb) { u_long m = nb ? 1 : 0; ioctlsocket(s, FIONBIO, &m); }
  static void setRecvTimeout(sock_t s, int ms) { DWORD t = ms; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof t); }
#else
  #include <arpa/inet.h>
  #include <fcntl.h>
  #include <netinet/in.h>
  #include <sys/socket.h>
  #include <sys/time.h>
  #include <unistd.h>
  typedef int sock_t;
  #define CLOSESOCK ::close
  static void setNonBlocking(sock_t s, bool nb) {
    int f = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, nb ? (f | O_NONBLOCK) : (f & ~O_NONBLOCK));
  }
  static void setRecvTimeout(sock_t s, int ms) {
    timeval tv{ms / 1000, (ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  }
#endif

WebServer::WebServer(int) : port_(0) {}

#include "../sim.h"

void WebServer::begin() {
#ifdef _WIN32
  WSADATA w;
  WSAStartup(MAKEWORD(2, 2), &w);
#endif
  port_ = g_sim.port;
#ifdef _WIN32
  sock_t s = socket(AF_INET, SOCK_STREAM, 0);
#else
  sock_t s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);   // don't leak into ESP.restart()'s exec
#endif
  int one = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons((uint16_t)port_);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(s, (sockaddr*)&a, sizeof a) != 0 || listen(s, 4) != 0) {
    printf("[portal] can't listen on 127.0.0.1:%d (use --port)\n", port_);
    CLOSESOCK(s);
    return;
  }
  setNonBlocking(s, true);
  listenFd_ = (long)s;
  printf("[portal] setup page: http://localhost:%d/\n", port_);
}

static int hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
static std::string urldecode(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o += ' ';
    else if (s[i] == '%' && i + 2 < s.size() && hexv(s[i + 1]) >= 0 && hexv(s[i + 2]) >= 0) {
      o += (char)(hexv(s[i + 1]) * 16 + hexv(s[i + 2]));
      i += 2;
    } else o += s[i];
  }
  return o;
}
static void parseForm(const std::string& q, std::map<std::string, std::string>& out) {
  size_t start = 0;
  while (start <= q.size()) {
    size_t amp = q.find('&', start);
    if (amp == std::string::npos) amp = q.size();
    std::string kv = q.substr(start, amp - start);
    if (!kv.empty()) {
      size_t eq = kv.find('=');
      if (eq == std::string::npos) out[urldecode(kv)] = "";
      else out[urldecode(kv.substr(0, eq))] = urldecode(kv.substr(eq + 1));
    }
    start = amp + 1;
  }
}

void WebServer::handleClient() {
  if (listenFd_ < 0) return;
  sock_t c = accept((sock_t)listenFd_, nullptr, nullptr);
#ifdef _WIN32
  if (c == INVALID_SOCKET) return;
#else
  if (c < 0) return;
#endif
  setNonBlocking(c, false);
  setRecvTimeout(c, 2000);

  std::string req;
  char buf[4096];
  size_t headerEnd = std::string::npos;
  while (headerEnd == std::string::npos) {
    int n = recv(c, buf, sizeof buf, 0);
    if (n <= 0) { CLOSESOCK(c); return; }
    req.append(buf, n);
    headerEnd = req.find("\r\n\r\n");
    if (req.size() > 65536) { CLOSESOCK(c); return; }
  }
  std::string head = req.substr(0, headerEnd);
  std::string body = req.substr(headerEnd + 4);
  size_t contentLen = 0;
  {
    std::string lh = head;
    for (auto& ch : lh) ch = (char)tolower((unsigned char)ch);
    size_t p = lh.find("content-length:");
    if (p != std::string::npos) contentLen = (size_t)atol(lh.c_str() + p + 15);
  }
  while (body.size() < contentLen) {
    int n = recv(c, buf, sizeof buf, 0);
    if (n <= 0) break;
    body.append(buf, n);
  }

  size_t sp1 = head.find(' '), sp2 = head.find(' ', sp1 + 1);
  std::string method = head.substr(0, sp1);
  std::string target = head.substr(sp1 + 1, sp2 - sp1 - 1);
  std::string path = target, query;
  size_t qm = target.find('?');
  if (qm != std::string::npos) { path = target.substr(0, qm); query = target.substr(qm + 1); }

  args_.clear();
  extraHeaders_.clear();
  host_.clear();
  authHeader_.clear();
  {
    size_t pos = head.find("\r\n");
    while (pos != std::string::npos && pos + 2 < head.size()) {
      size_t e = head.find("\r\n", pos + 2);
      std::string line = head.substr(pos + 2, (e == std::string::npos ? head.size() : e) - pos - 2);
      size_t c = line.find(':');
      if (c != std::string::npos) {
        std::string k = line.substr(0, c), v = line.substr(c + 1);
        while (!v.empty() && v[0] == ' ') v.erase(0, 1);
        for (auto& ch : k) ch = (char)tolower((unsigned char)ch);
        if (k == "host") host_ = v;
        if (k == "authorization") authHeader_ = v;
      }
      pos = e;
    }
  }
  parseForm(query, args_);
  if (method == "POST") parseForm(body, args_);

  clientFd_ = (long)c;
  HTTPMethod m = method == "POST" ? HTTP_POST : HTTP_GET;
  bool handled = false;
  for (auto& r : routes_) {
    if (r.path == path && (r.m == HTTP_ANY || r.m == m)) { r.fn(); handled = true; break; }
  }
  if (!handled) {
    if (notFound_) notFound_();
    else send(404, "text/plain", "not found");
  }
  if (clientFd_ >= 0) { CLOSESOCK((sock_t)clientFd_); clientFd_ = -1; }
}

void WebServer::send(int code, const char* type, const String& body) {
  if (clientFd_ < 0) return;
  const char* reason = code == 200 ? "OK" : code == 303 ? "See Other" : code == 404 ? "Not Found" : code == 401 ? "Unauthorized" : code == 302 ? "Found" : "Status";
  std::string r = "HTTP/1.1 " + std::to_string(code) + " " + reason + "\r\n";
  r += std::string("Content-Type: ") + type + "\r\n";
  r += "Content-Length: " + std::to_string(body.length()) + "\r\n";
  r += extraHeaders_;
  r += "Connection: close\r\n\r\n";
  r += body.c_str();
  size_t sent = 0;
  while (sent < r.size()) {
    int n = ::send((sock_t)clientFd_, r.data() + sent, (int)(r.size() - sent), 0);
    if (n <= 0) break;
    sent += n;
  }
  CLOSESOCK((sock_t)clientFd_);
  clientFd_ = -1;
  extraHeaders_.clear();
}

bool WebServer::authenticate(const char* user, const char* pass) {
  if (authHeader_.compare(0, 6, "Basic ") != 0) return false;
  String expect = base64::encode(String(user) + ":" + pass);
  return authHeader_.substr(6) == expect.c_str();
}

void WebServer::requestAuthentication() {
  sendHeader("WWW-Authenticate", "Basic realm=\"Lyricue\"");
  send(401, "text/plain", "Authentication required");
}

String WebServer::arg(const char* name) {
  auto it = args_.find(name);
  return it == args_.end() ? String() : String(it->second);
}
