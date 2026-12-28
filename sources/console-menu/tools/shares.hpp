#pragma once
#include <curl/curl.h>
#include <expat.h>
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
struct RemoteEntry {
  string name;
  bool dir;
  uint64_t bytes;
};
struct Share {
  string url, user, pass;
  bool smb() const { return url.rfind("smb://", 0) == 0; }
};
static string encode(string s) {
  string r;
  const char *hex = "0123456789ABCDEF";
  for (unsigned char c : s)
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/')
      r += c;
    else {
      r += '%';
      r += hex[c >> 4];
      r += hex[c & 15];
    }
  return r;
}
struct Dav {
  string field, href, size;
  bool isdir = false, error = false;
  vector<RemoteEntry> rows;
  static string tag(string s) { return s.substr(s.rfind(':') + 1); }
  static void start(void *ctx, const char *n, const char **) {
    auto &d = *(Dav *)ctx;
    d.field = tag(n);
    if (d.field == "response") {
      d.href.clear();
      d.size.clear();
      d.isdir = false;
    }
    if (d.field == "collection")
      d.isdir = true;
  }
  static void data(void *ctx, const char *t, int n) {
    auto &d = *(Dav *)ctx;
    if (d.field == "href")
      d.href.append(t, n);
    if (d.field == "getcontentlength")
      d.size.append(t, n);
  }
  static void end(void *ctx, const char *n) {
    auto &d = *(Dav *)ctx;
    d.field.clear();
    if (tag(n) != "response")
      return;
    try {
      auto p = d.href;
      if (p.find("://") != string::npos)
        p = p.substr(p.find('/', p.find("://") + 3));
      if (!p.empty() && p.back() == '/')
        p.pop_back();
      d.rows.push_back({unquote(p), d.isdir, strtoull(d.size.c_str(), nullptr, 10)});
    } catch (...) {
      d.error = true;
    }
  }
  vector<RemoteEntry> parse(string xml, string prefix) {
    need(xml.find("<!DOCTYPE") == string::npos, "Unsupported XML");
    auto parser = XML_ParserCreate(nullptr);
    need(parser, "XML unavailable");
    XML_SetUserData(parser, this);
    XML_SetElementHandler(parser, start, end);
    XML_SetCharacterDataHandler(parser, data);
    int ok = XML_Parse(parser, xml.data(), xml.size(), 1);
    XML_ParserFree(parser);
    need(ok && !error, "Invalid WebDAV response");
    vector<RemoteEntry> out;
    for (auto e : rows)
      if (e.name.rfind(prefix, 0) == 0 && valid(e.name.substr(prefix.size()))) {
        e.name = e.name.substr(prefix.size());
        out.push_back(e);
      }
    return out;
  }
};
struct Sink {
  string listing;
  Temp *temp;
  static size_t write(char *b, size_t sz, size_t count, void *data) {
    auto &s = *(Sink *)data;
    size_t n = sz * count;
    try {
      progress(n);
      if (s.temp)
        s.temp->put(b, n);
      else {
        if (n + s.listing.size() > 4194304)
          return 0;
        s.listing.append(b, n);
      }
      return n;
    } catch (...) {
      return 0;
    }
  }
};
static vector<RemoteEntry> dav(Share a, string relative, Temp *out) {
  std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> h(curl_easy_init(), curl_easy_cleanup);
  need(!!h, "WebDAV unavailable");
  string url = a.url + "/" + encode(relative);
  if (!out && url.back() != '/')
    url += '/';
  Sink sink{{}, out};
  auto c = h.get();
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 6L);
  curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 10L);
  curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 10L);
  curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, Sink::write);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &sink);
  if (!a.user.empty()) {
    need(url.rfind("https://", 0) == 0, "Use HTTPS for passwords");
    curl_easy_setopt(c, CURLOPT_USERNAME, a.user.c_str());
    curl_easy_setopt(c, CURLOPT_PASSWORD, a.pass.c_str());
  }
  auto headers = curl_slist_append(nullptr, "Depth: 1");
  if (!out) {
    curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, "PROPFIND");
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
  }
  auto result = curl_easy_perform(c);
  long code = 0;
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
  curl_slist_free_all(headers);
  need(result == CURLE_OK && code == (out ? 200 : 207), "Check WebDAV URL or access");
  if (out)
    return {};
  return Dav{}.parse(sink.listing, unquote(url.substr(url.find('/', url.find("://") + 3))));
}
static vector<RemoteEntry> smb(Share a, string relative, Temp *out) {
  std::unique_ptr<smb2_context, decltype(&smb2_destroy_context)> ctx(smb2_init_context(),
                                                                     smb2_destroy_context);
  auto c = ctx.get();
  need(c, "SMB unavailable");
  smb2_set_timeout(c, 6);
  string dest = a.url.substr(6);
  auto cut = dest.find('/');
  need(cut != string::npos, "Use smb://host/share");
  auto host = dest.substr(0, cut), share = dest.substr(cut + 1);
  need(valid(share) && !host.empty(), "Use smb://host/share");
  const bool guest = a.user.empty() && a.pass.empty();
  if (guest)
    a.user = "Guest";
  smb2_set_user(c, a.user.c_str());
  smb2_set_password(c, guest ? nullptr : a.pass.c_str());
  if (smb2_connect_share(c, host.c_str(), share.c_str(), a.user.c_str())) {
#ifndef __SWITCH__
    fprintf(stderr, "SMB connection: %s\n", smb2_get_error(c));
#endif
    throw std::runtime_error("Check SMB address and account");
  }
  vector<RemoteEntry> entries;
  if (out) {
    auto f = smb2_open(c, relative.c_str(), O_RDONLY);
    need(f, "Cannot read remote file");
    vector<uint8_t> b(std::min<unsigned>(smb2_get_max_read_size(c), 131072));
    need(b.size(), "SMB read unavailable");
    for (;;) {
      int n = smb2_read(c, f, b.data(), b.size());
      need(n >= 0, "SMB read failed");
      if (!n)
        break;
      out->put(b.data(), n);
      progress(n);
    }
    smb2_close(c, f);
  } else {
    auto dir = smb2_opendir(c, relative.c_str());
    need(dir, "Cannot read SMB directory");
    while (auto e = smb2_readdir(c, dir)) {
      progress(0);
      if (valid(e->name) && e->st.smb2_type <= SMB2_TYPE_DIRECTORY)
        entries.push_back({e->name, e->st.smb2_type == SMB2_TYPE_DIRECTORY, e->st.smb2_size});
      if (entries.size() == 4096)
        break;
    }
    smb2_closedir(c, dir);
  }
  smb2_disconnect_share(c);
  return entries;
}
static void shares();
static void browseShare(Share a, string dir) {
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  show("Connecting", a.url, shares);
  page.screen = Screen::Loading;
  auto records = std::make_shared<vector<RemoteEntry>>();
  enqueue(
      "Network folder",
      [=] {
        Network n;
        *records = a.smb() ? smb(a, dir, nullptr) : dav(a, dir, nullptr);
      },
      [=] {
        if (page.title != "Connecting")
          return;
        show("Network files", a.url + "/" + dir, [=] {
          if (dir.empty())
            shares();
          else
            browseShare(a, dir.find('/') == string::npos ? "" : parent(dir));
        });
        for (auto e : *records) {
          auto path = dir.empty() ? e.name : dir + "/" + e.name;
          row(e.name, e.dir ? "Folder" : sizeText(e.bytes) + "   ·   Copy to Downloads", [=] {
            if (e.dir) {
              browseShare(a, path);
              return;
            }
            confirm(
                "Copy to Downloads?", e.name,
                [=] {
                  home();
                  ensureWrite();
                  enqueue(e.name, [=] {
                    Network n;
                    string target = sd + "/Downloads/" + e.name;
                    make(parent(target));
                    Temp temp(target);
                    if (a.smb())
                      smb(a, path, &temp);
                    else
                      dav(a, path, &temp);
                    if (e.bytes)
                      need(lseek(temp.fd, 0, SEEK_CUR) == (off_t)e.bytes, "Short transfer");
                    temp.finish(target);
                  });
                },
                [=] { browseShare(a, dir); });
          });
        }
      });
}
static void connectShare(string url) {
  while (!url.empty() && url.back() == '/')
    url.pop_back();
  bool plain = url.rfind("http://", 0) == 0;
  need((plain || url.rfind("https://", 0) == 0 || url.rfind("smb://", 0) == 0) &&
           url.find_first_of("@?#\\ \r\n") == string::npos && url.size() < 512,
       "Enter a server URL without credentials");
  show("Network folder", url, shares);
  row("Guest", "Read files from this share", [=] { browseShare({url, "", ""}, ""); });
  if (!plain)
    row("Sign in", "This session only", [=] {
      auto user = ask("Username");
      if (user.empty())
        return;
      auto pass = ask("Password", "", true);
      if (!pass.empty())
        browseShare({url, user, pass}, "");
    });
  row("Save address", "Only the URL is stored", [=] {
    string path = base + "/shares/" + uniqueId() + ".txt";
    make(parent(path));
    Temp file(path);
    file.put(url.data(), url.size());
    file.finish(path);
    shares();
  });
}
static void shares() {
  show("Network", "Share files with a browser or copy files from a server");
  const auto session = sharing.lock();
  const bool running = session && !session->cancel && !session->ended;
  row(running ? "Web Manager   ·   Running" : "Web Manager",
      running ? "Show address and stop sharing" : "Share SD files on the local network", web);
  for (string prefix : {"smb://", "https://", "http://"})
    row(prefix == "smb://" ? "SMB 2 / 3" : "WebDAV", prefix + "host/share", [=] {
      auto url = ask("Server address", prefix);
      if (!url.empty())
        connectShare(url);
    });
  for (auto p : list(base + "/shares", 20)) {
    if (!ends(p, ".txt") || length(p) > 512)
      continue;
    std::ifstream f(p);
    string url;
    if (std::getline(f, url))
      row(url, "Saved address", [url] { connectShare(url); });
  }
}
