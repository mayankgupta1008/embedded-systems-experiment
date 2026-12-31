#pragma once

#include <cstddef>

#include <esp_http_server.h>

#include "storage_sd.hpp"

namespace photodrive::webdav {

inline constexpr std::size_t kIoBufferBytes = 32U * 1024U;
inline constexpr std::size_t kHttpdStackBytes = 12U * 1024U;
inline constexpr std::size_t kMoveDestMaxBytes = 512U;

/// ESP-IDF esp_http_server WebDAV server backed by SdStorage.
class WebDavServer {
 public:
  explicit WebDavServer(storage::SdStorage &storage);
  ~WebDavServer();

  WebDavServer(const WebDavServer &) = delete;
  WebDavServer &operator=(const WebDavServer &) = delete;

  /// Start the HTTP/WebDAV server and register all route handlers. Requests need this login.
  bool start(const char *user, const char *password);
  void stop();
  bool isRunning() const { return server_ != nullptr; }

 private:
  static esp_err_t handleOptions(httpd_req_t *r);
  static esp_err_t handlePropfind(httpd_req_t *r);
  static esp_err_t handleGet(httpd_req_t *r);
  static esp_err_t handleHead(httpd_req_t *r);
  static esp_err_t handlePut(httpd_req_t *r);
  static esp_err_t handleDelete(httpd_req_t *r);
  static esp_err_t handleMkcol(httpd_req_t *r);
  static esp_err_t handleMove(httpd_req_t *r);

  esp_err_t onPropfind(httpd_req_t *r);
  esp_err_t onGet(httpd_req_t *r);
  esp_err_t onHead(httpd_req_t *r);
  esp_err_t onPut(httpd_req_t *r);
  esp_err_t onDelete(httpd_req_t *r);
  esp_err_t onMkcol(httpd_req_t *r);
  esp_err_t onMove(httpd_req_t *r);

  bool preparePath(httpd_req_t *r, std::string &fat_path, const char *root_reject_status,
                   esp_err_t &err_out) const;

  storage::SdStorage &storage_;
  httpd_handle_t server_ = nullptr;
  char *io_buf_ = nullptr;
  std::size_t io_buf_size_ = 0;
  std::string login_;  // expected "Authorization" header
};

}  // namespace photodrive::webdav
