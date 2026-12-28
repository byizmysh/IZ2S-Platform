#pragma once
#include <sys/socket.h>
#include <arpa/inet.h>
#include <poll.h>
#include <netinet/in.h>
#include <cstdlib>
static const string html =
#include "web.inc"
    ;
static string ipText(uint32_t addr) {
  char buf[INET_ADDRSTRLEN] = {};
  inet_ntop(AF_INET, &addr, buf, sizeof buf);
  return buf;
}
#ifdef __SWITCH__
#ifdef IZ_EMBEDDED
extern "C" uint32_t iz_pc_open_sockets(void);
static uint32_t toolsSockets() { return iz_pc_open_sockets(); }
static void releaseSockets() {} // Owned by the launcher, shared with FTP.
#else
static uint32_t toolsSockets() { return socketInitializeDefault(); }
static void releaseSockets() { socketExit(); }
#endif
#endif
struct Network {
  uint32_t ip = htonl(INADDR_LOOPBACK), mask = htonl(0xff000000);
  Network() {
#ifdef __SWITCH__
    need(!toolsSockets(), "Network unavailable");
    if (nifmInitialize(NifmServiceType_User)) {
      releaseSockets();
      throw std::runtime_error("Check connection");
    }
    uint32_t a, b, c;
    if (nifmGetCurrentIpConfigInfo(&ip, &mask, &a, &b, &c) || !ip || !mask) {
      nifmExit();
      releaseSockets();
      throw std::runtime_error("Waiting for IP");
    }
#endif
  }
  ~Network() {
#ifdef __SWITCH__
    nifmExit();
    releaseSockets();
#endif
  }
};
struct Socket {
  int fd;
  ~Socket() {
    if (fd >= 0)
      close(fd);
  }
};
static string unquote(string s) {
  string r;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '%') {
      need(i + 2 < s.size() && isxdigit(s[i + 1]) && isxdigit(s[i + 2]), "Path");
      r += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else
      r += s[i];
  }
  return r;
}
static string quote(const string &s) {
  string r = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\')
      r += '\\';
    r += c;
  }
  return r + "\"";
}
static string webPath(string relative) {
  string p = relative.empty() ? sd : sd + "/" + relative;
  need(safe(p) && !inside(lower(p), base + "/game-saves") && !inside(lower(p), sd + "/savetransfer") &&
           !inside(lower(p), sd + "/jksv"),
       "Private path");
  for (size_t off = 0; off < relative.size();) {
    size_t n = relative.find('/', off);
    need(relative[off] != '.', "Private path");
    if (n == string::npos)
      break;
    off = n + 1;
  }
  return p;
}
static void sendAll(int fd, const char *p, size_t len) {
  while (len) {
    progress(0);
    auto n = send(fd, p, len, 0);
    need(n > 0, "Client disconnected");
    p += n;
    len -= n;
  }
}
static void respond(int fd, string body, string type = "text/plain", int code = 200) {
  string h = "HTTP/1.1 " + std::to_string(code) + (code == 200 ? " OK" : " Error") +
             "\r\nContent-Type: " + type +
             "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: "
             "nosniff\r\nX-Frame-Options: DENY\r\nContent-Length: " +
             std::to_string(body.size()) + "\r\n\r\n";
  sendAll(fd, h.data(), h.size());
  sendAll(fd, body.data(), body.size());
}
static string header(const string &head, string name) {
  auto pos = head.find("\r\n" + name + ":");
  if (pos == string::npos)
    return {};
  pos = head.find_first_not_of(" \t", pos + name.size() + 3);
  return head.substr(pos, head.find("\r\n", pos) - pos);
}
static void serveOne(int fd, const string &key, int &bad) {
  string req;
  char buf[32768];
  size_t split;
  while ((split = req.find("\r\n\r\n")) == string::npos) {
    int n = recv(fd, buf, 4096, 0);
    need(n > 0 && req.size() < 16384, "Header");
    req.append(buf, n);
  }
  auto pos = req.find(" HTTP/");
  need(pos < split, "Request");
  string url = req.substr(0, pos), h = lower(req.substr(pos, split - pos + 2));
  if (url == "GET /") {
    respond(fd, html, "text/html; charset=utf-8");
    return;
  }
  if (header(h, "x-iz2s") != key) {
    ++bad;
    respond(fd, "Check the code on IZ2S", "text/plain", 403);
    return;
  }
  auto q = url.find('?');
  need(q != string::npos, "Path");
  string op = url.substr(0, q), r = unquote(url.substr(q + 1)), p = webPath(r);
  if (op == "GET /list") {
    need(folder(p), "Folder unavailable");
    string body = "[";
    for (auto f : list(p))
      if (leaf(f)[0] != '.' && safe(f) && lower(f) != base + "/game-saves" &&
          lower(f) != sd + "/savetransfer" && lower(f) != sd + "/jksv") {
        if (body.size() > 1)
          body += ",";
        body += "[" + quote(leaf(f)) + "," + (folder(f) ? "true" : "false") + "," +
                std::to_string(length(f)) + "]";
      }
    respond(fd, body + "]", "application/json");
    return;
  }
  if (op == "GET /file") {
    need(!folder(p), "Select a file");
    File in(fopen(p.c_str(), "rb"), fclose);
    need(!!in, "File unavailable");
    string msg = "HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\nContent-Type: "
                 "application/octet-stream\r\nX-Content-Type-Options: nosniff\r\nContent-Length: " +
                 std::to_string(length(p)) + "\r\n\r\n";
    sendAll(fd, msg.data(), msg.size());
    while (size_t n = fread(buf, 1, sizeof buf, in.get())) {
      sendAll(fd, buf, n);
      progress(n);
    }
    return;
  }
  need(op == "PUT /put" && (r.rfind("Downloads/", 0) == 0 || r.rfind("Games/", 0) == 0) &&
           std::count(r.begin(), r.end(), '/') < 24,
       "Upload to Downloads or Games");
  need(!externalWrite, "SD in use");
  string len = header(h, "content-length");
  need(!len.empty() && len.size() <= 12 && len.find_first_not_of("0123456789") == string::npos,
       "Length required");
  uint64_t left = strtoull(len.c_str(), nullptr, 10);
  need(left <= (64ULL << 30), "File too large");
  make(parent(p));
  Temp file(p);
  auto part = req.substr(split + 4);
  need(part.size() <= left, "Length");
  file.put(part.data(), part.size());
  left -= part.size();
  progress(part.size());
  while (left) {
    int n = recv(fd, buf, std::min<uint64_t>(left, sizeof buf), 0);
    need(n > 0, "Interrupted");
    file.put(buf, n);
    left -= n;
    progress(n);
  }
  file.finish(p);
  respond(fd, "OK");
}
static void webLoop(int fd, uint32_t ip, uint32_t mask, string key) {
  int bad = 0;
  while (bad < 5) {
    progress(0);
    pollfd poller{fd, POLLIN, 0};
    int rc = poll(&poller, 1, 200);
    if (!rc)
      continue;
    need(rc > 0, "Network stopped");
    sockaddr_in a{};
    socklen_t n = sizeof a;
    Socket c{accept(fd, (sockaddr *)&a, &n)};
    if (c.fd < 0 || (a.sin_addr.s_addr & mask) != (ip & mask))
      continue;
    timeval tv{4, 0};
    setsockopt(c.fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(c.fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    try {
      serveOne(c.fd, key, bad);
    } catch (const std::exception &e) {
      try {
        respond(c.fd, e.what(), "text/plain", 400);
      } catch (...) {
      }
    }
  }
  throw std::runtime_error("Too many incorrect codes");
}
static std::weak_ptr<Task> sharing;
static string shareDetails;
static void shares();
static void showSharing() {
  Action stop = [] {
    if (auto session = sharing.lock())
      session->cancel = true;
    shares();
  };
  show("Web Manager", shareDetails, stop);
  page.screen = Screen::Sharing;
  row("Stop sharing", "Close network access", stop);
}
static void web() {
  if (auto session = sharing.lock(); session && !session->ended && !session->cancel) {
    showSharing();
    return;
  }
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  confirm(
      "Web Manager", "Local HTTP  ·  Share SD files on a trusted network only",
      [] {
        auto net = std::make_shared<Network>();
        auto server = std::make_shared<Socket>();
        server->fd = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in bindAddr{};
        bindAddr.sin_family = AF_INET;
        bindAddr.sin_port = htons(8080);
        bindAddr.sin_addr.s_addr = net->ip;
        int yes = 1;
        setsockopt(server->fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
        need(server->fd >= 0 && !bind(server->fd, (sockaddr *)&bindAddr, sizeof bindAddr) &&
                 !listen(server->fd, 4),
             "Cannot listen on port 8080");
#ifdef __SWITCH__
        auto code = std::to_string(randomGet64() % 900000 + 100000);
#else
        string code = "314159";
#endif
        enqueue("Web Manager", [=] { webLoop(server->fd, net->ip, net->mask, code); });
        sharing = jobs.front();
        shareDetails = "On your PC open   http://" + ipText(net->ip) + ":8080    ·    Code   " + code;
        showSharing();
      },
      shares);
}
