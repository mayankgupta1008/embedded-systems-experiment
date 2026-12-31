#include "webdav_server.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <string_view>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <mbedtls/base64.h>

namespace photodrive::webdav {
namespace {

constexpr const char *kTag = "webdav_server";

int hexValue(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

std::string asciiLower(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (unsigned char ch : input) out.push_back(static_cast<char>(std::tolower(ch)));
  return out;
}

bool hasParentTraversalSegment(std::string_view path) {
  std::size_t pos = 0;
  while (pos < path.size()) {
    const std::size_t next = path.find('/', pos);
    const std::size_t end = (next == std::string_view::npos) ? path.size() : next;
    if (path.substr(pos, end - pos) == "..") return true;
    if (next == std::string_view::npos) break;
    pos = next + 1;
  }
  return false;
}

bool uriToFatPath(std::string_view uri, std::string &out) {
  std::string decoded;
  decoded.reserve(uri.size());
  for (std::size_t i = 0; i < uri.size() && uri[i] != '?'; ++i) {
    char ch = uri[i];
    if (ch == '%' && i + 2 < uri.size()) {
      const int hi = hexValue(uri[i + 1]);
      const int lo = hexValue(uri[i + 2]);
      if (hi >= 0 && lo >= 0) {
        ch = static_cast<char>((hi << 4) | lo);
        i += 2;
      }
    }
    if (ch == '\0' || ch == '\\') return false;
    decoded.push_back(ch);
  }
  while (decoded.size() > 1 && decoded.back() == '/') decoded.pop_back();
  if (decoded.empty() || decoded.front() != '/' || hasParentTraversalSegment(decoded)) return false;
  out = "0:" + decoded;
  return true;
}

std::string percentEncodePath(std::string_view path) {
  std::string out;
  out.reserve(path.size());
  char hex[4];
  for (unsigned char ch : path) {
    if (std::isalnum(ch) != 0 || ch == '/' || ch == '-' || ch == '.' || ch == '_' || ch == '~') {
      out.push_back(static_cast<char>(ch));
    } else {
      std::snprintf(hex, sizeof(hex), "%%%02X", ch);
      out.append(hex);
    }
  }
  return out;
}

std::string formatFatHttpDate(uint16_t fat_date, uint16_t fat_time) {
  int month = static_cast<int>((fat_date >> 5) & 0x0F);
  int day = static_cast<int>(fat_date & 0x1F);
  int year = static_cast<int>(fat_date >> 9) + 1980;
  if (month < 1 || month > 12 || day < 1 || day > 31) {
    year = 1980;
    month = 1;
    day = 1;
  }
  std::tm local_tm = {};
  local_tm.tm_year = year - 1900;
  local_tm.tm_mon = month - 1;
  local_tm.tm_mday = day;
  local_tm.tm_hour = static_cast<int>(fat_time >> 11);
  local_tm.tm_min = static_cast<int>((fat_time >> 5) & 0x3F);
  local_tm.tm_sec = static_cast<int>(fat_time & 0x1F) * 2;
  local_tm.tm_isdst = -1;

  const std::time_t epoch = std::mktime(&local_tm);
  std::tm utc_tm = {};
  gmtime_r(&epoch, &utc_tm);
  char buf[40];
  std::strftime(buf, sizeof(buf), "%a, %d %b %Y %H:%M:%S GMT", &utc_tm);
  return std::string(buf);
}

std::string extractDestinationPath(std::string_view destination_header) {
  const std::size_t scheme_sep = destination_header.find("://");
  if (scheme_sep == std::string_view::npos) return std::string(destination_header);
  const std::size_t path_start = destination_header.find('/', scheme_sep + 3);
  if (path_start == std::string_view::npos) return {};
  return std::string(destination_header.substr(path_start));
}

bool isMovePathConflict(std::string_view from_fat_path, std::string_view to_fat_path) {
  const std::string lf = asciiLower(from_fat_path);
  const std::string lt = asciiLower(to_fat_path);
  if (lf == lt) return true;
  if (lf.size() > lt.size() && lf.compare(0, lt.size(), lt) == 0 && lf[lt.size()] == '/') return true;
  if (lt.size() > lf.size() && lt.compare(0, lf.size(), lf) == 0 && lt[lf.size()] == '/') return true;
  return false;
}

std::string buildPropfindEntryXml(std::string_view href, const storage::EntryInfo &info) {
  std::string xml = "<D:response><D:href>";
  xml += percentEncodePath(href);
  if (info.is_dir && (href.empty() || href.back() != '/')) xml.push_back('/');
  xml += "</D:href><D:propstat><D:prop><D:resourcetype>";
  if (info.is_dir) xml += "<D:collection/>";
  xml += "</D:resourcetype>";
  if (!info.is_dir) {
    xml += "<D:getcontentlength>" + std::to_string(info.size) + "</D:getcontentlength>";
  }
  xml += "<D:getlastmodified>" + formatFatHttpDate(info.fat_date, info.fat_time) +
         "</D:getlastmodified></D:prop><D:status>HTTP/1.1 200 OK</D:status></D:propstat></D:response>\n";
  return xml;
}

esp_err_t sendStatus(httpd_req_t *r, const char *status) {
  httpd_resp_set_status(r, status);
  return httpd_resp_send(r, nullptr, 0);
}

const char *mapFsStatusToHttp(storage::FsStatus status, const char *ok_status) {
  switch (status) {
    case storage::FsStatus::Ok:
      return ok_status;
    case storage::FsStatus::NotFound:
      return "404 Not Found";
    case storage::FsStatus::Exists:
      return "405 Method Not Allowed";
    case storage::FsStatus::NoPath:
      return "409 Conflict";
    case storage::FsStatus::IoError:
      return "500 Internal Server Error";
  }
  return "500 Internal Server Error";
}

struct PropfindCtx {
  httpd_req_t *req;
  std::string base_href;
};

bool emitPropfindChild(const storage::EntryInfo &entry, void *raw_ctx) {
  auto *ctx = static_cast<PropfindCtx *>(raw_ctx);
  const std::string xml = buildPropfindEntryXml(ctx->base_href + entry.name, entry);
  return httpd_resp_send_chunk(ctx->req, xml.c_str(), static_cast<ssize_t>(xml.size())) == ESP_OK;
}

struct PlainListCtx {
  httpd_req_t *req;
  bool any;
};

bool emitPlainListingChild(const storage::EntryInfo &entry, void *raw_ctx) {
  auto *ctx = static_cast<PlainListCtx *>(raw_ctx);
  const std::string line =
      entry.is_dir ? (entry.name + "/\n") : (entry.name + "  " + std::to_string(entry.size) + " bytes\n");
  ctx->any = true;
  return httpd_resp_send_chunk(ctx->req, line.c_str(), static_cast<ssize_t>(line.size())) == ESP_OK;
}

}  // namespace

WebDavServer::WebDavServer(storage::SdStorage &storage) : storage_(storage) {}

WebDavServer::~WebDavServer() { stop(); }

bool WebDavServer::start(const char *user, const char *password) {
  if (server_ != nullptr) return true;

  const std::string plain = std::string(user) + ":" + password;
  std::string base64(plain.size() * 4 / 3 + 4, '\0');
  std::size_t len = 0;
  mbedtls_base64_encode(reinterpret_cast<unsigned char *>(base64.data()), base64.size(), &len,
                        reinterpret_cast<const unsigned char *>(plain.data()), plain.size());
  login_ = "Basic " + base64.substr(0, len);

  io_buf_size_ = kIoBufferBytes;
  io_buf_ = static_cast<char *>(
      heap_caps_malloc(io_buf_size_, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (io_buf_ == nullptr) io_buf_ = static_cast<char *>(std::malloc(io_buf_size_));
  if (io_buf_ == nullptr) {
    ESP_LOGE(kTag, "Failed to allocate %u-byte I/O buffer", static_cast<unsigned>(io_buf_size_));
    io_buf_size_ = 0;
    return false;
  }

  struct RouteDef {
    httpd_method_t method;
    esp_err_t (*handler)(httpd_req_t *);
  };
  static const RouteDef kRoutes[] = {
      {HTTP_OPTIONS, handleOptions}, {HTTP_PROPFIND, handlePropfind}, {HTTP_GET, handleGet},
      {HTTP_HEAD, handleHead},       {HTTP_PUT, handlePut},           {HTTP_DELETE, handleDelete},
      {HTTP_MKCOL, handleMkcol},     {HTTP_MOVE, handleMove},
  };

  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.uri_match_fn = httpd_uri_match_wildcard;
  cfg.max_uri_handlers = sizeof(kRoutes) / sizeof(kRoutes[0]);
  cfg.stack_size = kHttpdStackBytes;
  cfg.lru_purge_enable = true;

  if (httpd_start(&server_, &cfg) != ESP_OK) {
    ESP_LOGE(kTag, "httpd_start failed");
    std::free(io_buf_);
    io_buf_ = nullptr;
    io_buf_size_ = 0;
    server_ = nullptr;
    return false;
  }

  for (const auto &rt : kRoutes) {
    httpd_uri_t u = {};
    u.uri = "/*";
    u.method = rt.method;
    u.handler = rt.handler;
    u.user_ctx = this;
    httpd_register_uri_handler(server_, &u);
  }
  ESP_LOGI(kTag, "WebDAV server started (%u routes, %u KB buffer)",
           static_cast<unsigned>(cfg.max_uri_handlers),
           static_cast<unsigned>(io_buf_size_ / 1024));
  return true;
}

void WebDavServer::stop() {
  if (server_ != nullptr) {
    httpd_stop(server_);
    server_ = nullptr;
  }
  if (io_buf_ != nullptr) {
    std::free(io_buf_);
    io_buf_ = nullptr;
    io_buf_size_ = 0;
  }
}

bool WebDavServer::preparePath(httpd_req_t *r, std::string &fat_path,
                               const char *root_reject_status, esp_err_t &err_out) const {
  char login[160] = {};
  httpd_req_get_hdr_value_str(r, "Authorization", login, sizeof(login));
  if (login_ != login) {
    httpd_resp_set_hdr(r, "WWW-Authenticate", "Basic realm=\"photodrive\"");
    err_out = sendStatus(r, "401 Unauthorized");
    return false;
  }
  if (!storage_.isMounted()) {
    err_out = sendStatus(r, "503 Service Unavailable");
    return false;
  }
  if (!uriToFatPath(r->uri, fat_path)) {
    err_out = sendStatus(r, "400 Bad Request");
    return false;
  }
  if (root_reject_status != nullptr && fat_path == "0:/") {
    err_out = sendStatus(r, root_reject_status);
    return false;
  }
  return true;
}

esp_err_t WebDavServer::handleOptions(httpd_req_t *r) {
  httpd_resp_set_hdr(r, "DAV", "1");  // Class 1 (no LOCK): macOS Finder mounts read-only
  httpd_resp_set_hdr(r, "Allow", "OPTIONS, GET, HEAD, PUT, DELETE, PROPFIND, MKCOL, MOVE");
  return sendStatus(r, "200 OK");
}

esp_err_t WebDavServer::handlePropfind(httpd_req_t *r) {
  return static_cast<WebDavServer *>(r->user_ctx)->onPropfind(r);
}
esp_err_t WebDavServer::handleGet(httpd_req_t *r) {
  return static_cast<WebDavServer *>(r->user_ctx)->onGet(r);
}
esp_err_t WebDavServer::handleHead(httpd_req_t *r) {
  return static_cast<WebDavServer *>(r->user_ctx)->onHead(r);
}
esp_err_t WebDavServer::handlePut(httpd_req_t *r) {
  return static_cast<WebDavServer *>(r->user_ctx)->onPut(r);
}
esp_err_t WebDavServer::handleDelete(httpd_req_t *r) {
  return static_cast<WebDavServer *>(r->user_ctx)->onDelete(r);
}
esp_err_t WebDavServer::handleMkcol(httpd_req_t *r) {
  return static_cast<WebDavServer *>(r->user_ctx)->onMkcol(r);
}
esp_err_t WebDavServer::handleMove(httpd_req_t *r) {
  return static_cast<WebDavServer *>(r->user_ctx)->onMove(r);
}

esp_err_t WebDavServer::onPropfind(httpd_req_t *r) {
  std::string path;
  esp_err_t err = ESP_OK;
  if (!preparePath(r, path, nullptr, err)) return err;

  storage::EntryInfo info;
  if (!storage_.stat(path, info)) return sendStatus(r, "404 Not Found");

  char depth[10] = "1";  // Depth: infinity is served as depth 1
  httpd_req_get_hdr_value_str(r, "Depth", depth, sizeof(depth));

  httpd_resp_set_status(r, "207 Multi-Status");
  httpd_resp_set_type(r, "application/xml; charset=utf-8");
  httpd_resp_sendstr_chunk(r,
                           "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                           "<D:multistatus xmlns:D=\"DAV:\">\n");

  const std::string href = path.substr(2);  // drop "0:"
  const std::string self_xml = buildPropfindEntryXml(href, info);
  httpd_resp_send_chunk(r, self_xml.c_str(), static_cast<ssize_t>(self_xml.size()));

  if (info.is_dir && depth[0] != '0') {
    PropfindCtx ctx{r, href == "/" ? "/" : href + "/"};
    storage_.listDir(path, emitPropfindChild, &ctx);
  }
  httpd_resp_sendstr_chunk(r, "</D:multistatus>\n");
  return httpd_resp_send_chunk(r, nullptr, 0);
}

esp_err_t WebDavServer::onGet(httpd_req_t *r) {
  std::string path;
  esp_err_t err = ESP_OK;
  if (!preparePath(r, path, nullptr, err)) return err;

  storage::EntryInfo info;
  if (!storage_.stat(path, info)) return sendStatus(r, "404 Not Found");

  if (info.is_dir) {
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    PlainListCtx ctx{r, false};
    storage_.listDir(path, emitPlainListingChild, &ctx);
    if (!ctx.any) httpd_resp_sendstr_chunk(r, "(empty)\n");
    return httpd_resp_send_chunk(r, nullptr, 0);
  }

  storage::FatFile file;
  if (!file.openRead(path)) return sendStatus(r, "404 Not Found");

  httpd_resp_set_type(r, "application/octet-stream");
  esp_err_t send_err = ESP_OK;
  std::size_t bytes_read = 0;
  while (send_err == ESP_OK && file.read(io_buf_, io_buf_size_, bytes_read) && bytes_read > 0) {
    send_err = httpd_resp_send_chunk(r, io_buf_, static_cast<ssize_t>(bytes_read));
  }
  file.close();
  return send_err == ESP_OK ? httpd_resp_send_chunk(r, nullptr, 0) : send_err;
}

esp_err_t WebDavServer::onHead(httpd_req_t *r) {
  std::string path;
  esp_err_t err = ESP_OK;
  if (!preparePath(r, path, nullptr, err)) return err;

  storage::EntryInfo info;
  return sendStatus(r, storage_.stat(path, info) ? "200 OK" : "404 Not Found");
}

esp_err_t WebDavServer::onPut(httpd_req_t *r) {
  if (httpd_req_get_hdr_value_len(r, "Transfer-Encoding") > 0) {
    // esp_http_server cannot read chunked request bodies; close socket to avoid stream desync.
    sendStatus(r, "411 Length Required");
    return ESP_FAIL;
  }

  std::string path;
  esp_err_t err = ESP_OK;
  if (!preparePath(r, path, "400 Bad Request", err)) return err;

  storage::EntryInfo info;
  const bool existed = storage_.stat(path, info);
  if (existed && info.is_dir) return sendStatus(r, "405 Method Not Allowed");

  char expect_hdr[16] = {};
  if (httpd_req_get_hdr_value_str(r, "Expect", expect_hdr, sizeof(expect_hdr)) == ESP_OK &&
      strcasecmp(expect_hdr, "100-continue") == 0) {
    httpd_send(r, "HTTP/1.1 100 Continue\r\n\r\n", 25);
  }

  // The old file stays until the new one is complete.
  const std::string part = path + ".uploading";
  storage::FatFile file;
  if (!file.openWriteTruncate(part)) return sendStatus(r, "409 Conflict");

  std::size_t left = r->content_len;
  std::size_t fill = 0;
  int timeouts = 0;
  bool ok = true;
  const int64_t t0_us = esp_timer_get_time();
  int64_t sd_us = 0;

  while (ok && left > 0) {
    const std::size_t want = std::min(left, io_buf_size_ - fill);
    const int n = httpd_req_recv(r, io_buf_ + fill, want);
    if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;
    if (n <= 0) {
      ok = false;
      break;
    }
    fill += static_cast<std::size_t>(n);
    left -= static_cast<std::size_t>(n);

    if (fill == io_buf_size_ || left == 0) {
      const int64_t w0_us = esp_timer_get_time();
      ok = file.writeAll(io_buf_, fill);
      sd_us += esp_timer_get_time() - w0_us;
      fill = 0;
    }
  }

  ok = file.close() && ok;
  if (!ok) {
    storage_.unlink(part);
    sendStatus(r, "500 Internal Server Error");
    return ESP_FAIL;
  }
  if (existed) storage_.unlink(path);  // FatFs does not rename over an existing file
  if (storage_.rename(part, path) != storage::FsStatus::Ok) {
    return sendStatus(r, "500 Internal Server Error");  // the complete new file stays as .uploading
  }

  const uint32_t ms =
      static_cast<uint32_t>(std::max<int64_t>(1, (esp_timer_get_time() - t0_us) / 1000));
  const uint32_t sd_ms = static_cast<uint32_t>(sd_us / 1000);
  const unsigned kbps = static_cast<unsigned>(r->content_len / 1.024 / ms);
  ESP_LOGI(kTag, "PUT %s: %u bytes in %u ms (SD write %u ms) = %u KB/s", path.c_str() + 2,
           static_cast<unsigned>(r->content_len), static_cast<unsigned>(ms),
           static_cast<unsigned>(sd_ms), kbps);
  return sendStatus(r, existed ? "204 No Content" : "201 Created");
}

esp_err_t WebDavServer::onDelete(httpd_req_t *r) {
  std::string path;
  esp_err_t err = ESP_OK;
  if (!preparePath(r, path, "403 Forbidden", err)) return err;

  storage::EntryInfo info;
  if (!storage_.stat(path, info)) return sendStatus(r, "404 Not Found");
  return sendStatus(r, storage_.removeTree(path) ? "204 No Content" : "500 Internal Server Error");
}

esp_err_t WebDavServer::onMkcol(httpd_req_t *r) {
  std::string path;
  esp_err_t err = ESP_OK;
  if (!preparePath(r, path, "405 Method Not Allowed", err)) return err;

  return sendStatus(r, mapFsStatusToHttp(storage_.mkdir(path), "201 Created"));
}

esp_err_t WebDavServer::onMove(httpd_req_t *r) {
  std::string from;
  esp_err_t err = ESP_OK;
  if (!preparePath(r, from, "400 Bad Request", err)) return err;

  char dest[kMoveDestMaxBytes] = {};
  if (httpd_req_get_hdr_value_str(r, "Destination", dest, sizeof(dest)) != ESP_OK) {
    return sendStatus(r, "400 Bad Request");
  }

  const std::string dest_path = extractDestinationPath(dest);
  std::string to;
  if (dest_path.empty() || !uriToFatPath(dest_path, to) || to == "0:/") {
    return sendStatus(r, "400 Bad Request");
  }
  if (isMovePathConflict(from, to)) return sendStatus(r, "403 Forbidden");

  storage::EntryInfo info;
  const bool existed = storage_.stat(to, info);
  char overwrite[4] = "T";
  httpd_req_get_hdr_value_str(r, "Overwrite", overwrite, sizeof(overwrite));
  if (existed && (overwrite[0] == 'F' || !storage_.removeTree(to))) {
    return sendStatus(r, "412 Precondition Failed");
  }

  const storage::FsStatus res = storage_.rename(from, to);
  return sendStatus(r, mapFsStatusToHttp(res, existed ? "204 No Content" : "201 Created"));
}

}  // namespace photodrive::webdav
