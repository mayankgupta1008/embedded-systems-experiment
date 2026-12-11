// Phase 4 — WebDAV server for the SD card (PhotoSync, our own test app, Finder read-only, curl).
//   curl -T photo.jpg http://photodrive.local/PhotoDrive/photo.jpg        -> upload (PUT)
//   curl -X PROPFIND -H "Depth: 1" http://photodrive.local/PhotoDrive/   -> list (WebDAV XML)
//   curl -X MKCOL http://photodrive.local/Trip                           -> new folder
//   curl -X MOVE -H "Destination: /PhotoDrive/b.jpg" http://photodrive.local/PhotoDrive/a.jpg
//   curl -X DELETE http://photodrive.local/PhotoDrive/photo.jpg
//   Browser: http://photodrive.local/  -> plain folder listing
// Server: ESP-IDF esp_http_server (own task, big recv chunks). Files: FatFs calls on drive "0:"
// (the card Arduino's SD.begin mounted), so a folder listing is one pass, no per-file stat.
// No password yet: home-LAN test only. Auth comes in Phase 5.
// NEVER formats: format_if_empty=false. User rule — formatting is the last option; user decides.
#include <WiFi.h>
#include <ESPmDNS.h>
#include <SPI.h>
#include <SD.h>
#include <esp_http_server.h>
#include <ff.h>
#include <time.h>
#include "secrets.h"  // WIFI_SSID, WIFI_PASS (+ optional TS_AUTHKEY) — repo-root include/, gitignored
#ifdef TS_AUTHKEY
#include <microlink.h>  // Tailscale-compatible VPN (github.com/CamM2325/microlink, beta)
static microlink_t *ml;
#endif

constexpr int SD_CS = 10, SD_MOSI = 11, SD_SCK = 12, SD_MISO = 13;
static char buf[32 * 1024];  // ponytail: one shared I/O buffer; httpd handles one request at a time

static esp_err_t sendStatus(httpd_req_t *r, const char *status) {
  httpd_resp_set_status(r, status);
  return httpd_resp_send(r, nullptr, 0);
}

// URL path -> FatFs path "0:/a/b" (percent-decoded, no trailing slash). Rejects "..", NUL, "\".
static bool fsPath(const char *uri, String &out) {
  String p;
  for (const char *c = uri; *c && *c != '?'; c++) {
    char ch = *c;
    if (ch == '%' && isxdigit((unsigned char)c[1]) && isxdigit((unsigned char)c[2])) {
      char h[3] = {c[1], c[2], 0};
      ch = (char)strtol(h, nullptr, 16);
      c += 2;
    }
    if (ch == 0 || ch == '\\') return false;
    p += ch;
  }
  while (p.length() > 1 && p.endsWith("/")) p.remove(p.length() - 1);
  if (!p.startsWith("/") || p.indexOf("/..") >= 0) return false;
  out = "0:" + p;
  return true;
}

// Percent-encode a path for <D:href> (also makes it XML-safe).
static String enc(const String &s) {
  String o;
  char h[4];
  for (unsigned i = 0; i < s.length(); i++) {
    unsigned char c = s[i];
    if (isalnum(c) || strchr("/-._~", c)) o += (char)c;
    else { snprintf(h, sizeof h, "%%%02X", c); o += h; }
  }
  return o;
}

// FAT date/time (local time, clock set by configTime) -> RFC 1123 GMT.
static String httpDate(const FILINFO &fi) {
  struct tm t = {};
  t.tm_year = (fi.fdate >> 9) + 80;
  t.tm_mon = ((fi.fdate >> 5) & 15) - 1;
  t.tm_mday = fi.fdate & 31;
  t.tm_hour = fi.ftime >> 11;
  t.tm_min = (fi.ftime >> 5) & 63;
  t.tm_sec = (fi.ftime & 31) * 2;
  t.tm_isdst = -1;
  time_t s = mktime(&t);
  char d[40];
  strftime(d, sizeof d, "%a, %d %b %Y %H:%M:%S GMT", gmtime(&s));
  return d;
}

// Stat that also works for the root, which FatFs f_stat rejects.
static bool statPath(const String &p, FILINFO &fi) {
  if (p != "0:/") return f_stat(p.c_str(), &fi) == FR_OK;
  fi = {};
  fi.fattrib = AM_DIR;
  fi.fdate = (1 << 5) | 1;  // 1980-01-01
  return true;
}

static void davEntry(httpd_req_t *r, const String &href, const FILINFO &fi) {
  bool dir = fi.fattrib & AM_DIR;
  String x = "<D:response><D:href>" + enc(href) + (dir && !href.endsWith("/") ? "/" : "") +
             "</D:href><D:propstat><D:prop><D:resourcetype>" + (dir ? "<D:collection/>" : "") +
             "</D:resourcetype>";
  if (!dir) x += "<D:getcontentlength>" + String((uint32_t)fi.fsize) + "</D:getcontentlength>";
  x += "<D:getlastmodified>" + httpDate(fi) +
       "</D:getlastmodified></D:prop><D:status>HTTP/1.1 200 OK</D:status></D:propstat></D:response>\n";
  httpd_resp_send_chunk(r, x.c_str(), x.length());
}

static esp_err_t onPropfind(httpd_req_t *r) {
  String p;
  FILINFO fi;
  if (!fsPath(r->uri, p)) return sendStatus(r, "400 Bad Request");
  if (!statPath(p, fi)) return sendStatus(r, "404 Not Found");
  char depth[10] = "1";  // ponytail: "infinity" is served as depth 1
  httpd_req_get_hdr_value_str(r, "Depth", depth, sizeof depth);
  httpd_resp_set_status(r, "207 Multi-Status");
  httpd_resp_set_type(r, "application/xml; charset=utf-8");
  httpd_resp_sendstr_chunk(r, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<D:multistatus xmlns:D=\"DAV:\">\n");
  String href = p.substring(2);  // drop "0:"
  davEntry(r, href, fi);
  FF_DIR d;
  if ((fi.fattrib & AM_DIR) && depth[0] != '0' && f_opendir(&d, p.c_str()) == FR_OK) {
    String base = href == "/" ? "/" : href + "/";
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) davEntry(r, base + fi.fname, fi);
    f_closedir(&d);
  }
  httpd_resp_sendstr_chunk(r, "</D:multistatus>\n");
  return httpd_resp_send_chunk(r, nullptr, 0);
}

static esp_err_t onGet(httpd_req_t *r) {
  String p;
  FILINFO fi;
  if (!fsPath(r->uri, p)) return sendStatus(r, "400 Bad Request");
  if (!statPath(p, fi)) return sendStatus(r, "404 Not Found");
  if (fi.fattrib & AM_DIR) {  // browser view: plain-text listing
    FF_DIR d;
    bool any = false;
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    if (f_opendir(&d, p.c_str()) == FR_OK) {
      while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        String line = String(fi.fname) + ((fi.fattrib & AM_DIR) ? String("/\n") : "  " + String((uint32_t)fi.fsize) + " bytes\n");
        httpd_resp_send_chunk(r, line.c_str(), line.length());
        any = true;
      }
      f_closedir(&d);
    }
    if (!any) httpd_resp_sendstr_chunk(r, "(empty)\n");
    return httpd_resp_send_chunk(r, nullptr, 0);
  }
  FIL f;
  UINT n;
  if (f_open(&f, p.c_str(), FA_READ) != FR_OK) return sendStatus(r, "404 Not Found");
  httpd_resp_set_type(r, "application/octet-stream");
  esp_err_t e = ESP_OK;
  while (e == ESP_OK && f_read(&f, buf, sizeof buf, &n) == FR_OK && n) e = httpd_resp_send_chunk(r, buf, n);
  f_close(&f);
  return e == ESP_OK ? httpd_resp_send_chunk(r, nullptr, 0) : e;
}

static esp_err_t onHead(httpd_req_t *r) {
  String p;
  FILINFO fi;
  return sendStatus(r, fsPath(r->uri, p) && statPath(p, fi) ? "200 OK" : "404 Not Found");
}

static esp_err_t onPut(httpd_req_t *r) {
  String p;
  FILINFO fi;
  if (httpd_req_get_hdr_value_len(r, "Transfer-Encoding")) {  // esp_http_server can't read chunked bodies
    sendStatus(r, "411 Length Required");
    return ESP_FAIL;  // close the socket: the unread body would corrupt the next request
  }
  if (!fsPath(r->uri, p) || p == "0:/") return sendStatus(r, "400 Bad Request");
  bool existed = f_stat(p.c_str(), &fi) == FR_OK;
  if (existed && (fi.fattrib & AM_DIR)) return sendStatus(r, "405 Method Not Allowed");
  char ex[16];
  if (httpd_req_get_hdr_value_str(r, "Expect", ex, sizeof ex) == ESP_OK && !strcasecmp(ex, "100-continue"))
    httpd_send(r, "HTTP/1.1 100 Continue\r\n\r\n", 25);  // curl otherwise waits 1 s before sending
  FIL f;  // ponytail: overwrite truncates first; write to a temp name + rename if partial overwrites ever matter
  if (f_open(&f, p.c_str(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return sendStatus(r, "409 Conflict");
  size_t left = r->content_len, fill = 0;
  int timeouts = 0;
  bool ok = true;
  uint32_t t0 = millis(), sdMs = 0;
  while (ok && left) {
    int n = httpd_req_recv(r, buf + fill, min(left, sizeof buf - fill));
    if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;
    if (n <= 0) { ok = false; break; }
    fill += n;
    left -= n;
    if (fill == sizeof buf || !left) {  // write 32KB at a time: big SD writes are fastest
      UINT bw;
      uint32_t w0 = millis();
      ok = f_write(&f, buf, fill, &bw) == FR_OK && bw == fill;
      sdMs += millis() - w0;
      fill = 0;
    }
  }
  ok = (f_close(&f) == FR_OK) && ok;
  if (!ok) {
    f_unlink(p.c_str());  // never leave a half-written photo behind
    sendStatus(r, "500 Internal Server Error");
    return ESP_FAIL;
  }
  uint32_t ms = max<uint32_t>(1, millis() - t0);
  Serial.printf("PUT %s: %u bytes in %u ms (SD write %u ms) = %u KB/s\n", p.c_str() + 2, (unsigned)r->content_len,
                (unsigned)ms, (unsigned)sdMs, (unsigned)(r->content_len / 1.024 / ms));
  return sendStatus(r, existed ? "204 No Content" : "201 Created");
}

// Delete a file or a whole folder. The folder is re-opened after every delete:
// FatFs does not allow removing entries of a directory that is being read.
static bool rmTree(const String &p) {
  FILINFO fi;
  if (f_stat(p.c_str(), &fi) != FR_OK) return false;
  while (fi.fattrib & AM_DIR) {
    FF_DIR d;
    FILINFO c;
    if (f_opendir(&d, p.c_str()) != FR_OK) return false;
    FRESULT fr = f_readdir(&d, &c);
    f_closedir(&d);
    if (fr != FR_OK) return false;
    if (!c.fname[0]) break;
    if (!rmTree(p + "/" + c.fname)) return false;
  }
  return f_unlink(p.c_str()) == FR_OK;
}

static esp_err_t onDelete(httpd_req_t *r) {
  String p;
  FILINFO fi;
  if (!fsPath(r->uri, p) || p == "0:/") return sendStatus(r, "403 Forbidden");
  if (f_stat(p.c_str(), &fi) != FR_OK) return sendStatus(r, "404 Not Found");
  return sendStatus(r, rmTree(p) ? "204 No Content" : "500 Internal Server Error");
}

static esp_err_t onMkcol(httpd_req_t *r) {
  String p;
  if (!fsPath(r->uri, p) || p == "0:/") return sendStatus(r, "405 Method Not Allowed");
  FRESULT fr = f_mkdir(p.c_str());
  return sendStatus(r, fr == FR_OK      ? "201 Created"
                       : fr == FR_EXIST ? "405 Method Not Allowed"
                       : fr == FR_NO_PATH ? "409 Conflict"
                                          : "500 Internal Server Error");
}

static esp_err_t onMove(httpd_req_t *r) {
  String from, to;
  char dest[512], ow[4] = "T";
  if (httpd_req_get_hdr_value_str(r, "Destination", dest, sizeof dest) != ESP_OK) return sendStatus(r, "400 Bad Request");
  const char *d = strstr(dest, "://");
  d = d ? strchr(d + 3, '/') : dest;  // absolute URL -> path
  if (!d || !fsPath(r->uri, from) || !fsPath(d, to) || from == "0:/" || to == "0:/") return sendStatus(r, "400 Bad Request");
  // FAT names are case-insensitive: compare lower-case so Overwrite never deletes the source itself.
  String lf = from, lt = to;
  lf.toLowerCase();
  lt.toLowerCase();
  if (lf == lt || lf.startsWith(lt + "/") || lt.startsWith(lf + "/")) return sendStatus(r, "403 Forbidden");
  FILINFO fi;
  bool existed = f_stat(to.c_str(), &fi) == FR_OK;
  httpd_req_get_hdr_value_str(r, "Overwrite", ow, sizeof ow);
  if (existed && (ow[0] == 'F' || !rmTree(to))) return sendStatus(r, "412 Precondition Failed");
  FRESULT fr = f_rename(from.c_str(), to.c_str());
  return sendStatus(r, fr == FR_OK        ? (existed ? "204 No Content" : "201 Created")
                       : fr == FR_NO_FILE ? "404 Not Found"
                       : fr == FR_NO_PATH ? "409 Conflict"
                                          : "500 Internal Server Error");
}

static esp_err_t onOptions(httpd_req_t *r) {
  httpd_resp_set_hdr(r, "DAV", "1");  // class 1: no LOCK, so macOS Finder mounts it read-only
  httpd_resp_set_hdr(r, "Allow", "OPTIONS, GET, HEAD, PUT, DELETE, PROPFIND, MKCOL, MOVE");
  return sendStatus(r, "200 OK");
}

static const struct {
  httpd_method_t method;
  esp_err_t (*handler)(httpd_req_t *);
} routes[] = {
    {HTTP_OPTIONS, onOptions}, {HTTP_PROPFIND, onPropfind}, {HTTP_GET, onGet},     {HTTP_HEAD, onHead},
    {HTTP_PUT, onPut},         {HTTP_DELETE, onDelete},     {HTTP_MKCOL, onMkcol}, {HTTP_MOVE, onMove},
};

void setup() {
  Serial.begin(115200);
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, SPI, 20000000, "/sd", 5, false)) Serial.println("SD mount failed");
  WiFi.useStaticBuffers(true);  // else Arduino overrides sdkconfig's WiFi buffer counts (64 -> 32 RX)
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  if (WiFi.waitForConnectResult(20000) != WL_CONNECTED) Serial.println("WiFi failed (2.4 GHz network? SSID/password?)");
  configTime(19800, 0, "pool.ntp.org");  // IST clock, for file timestamps
  MDNS.begin("photodrive");

  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.uri_match_fn = httpd_uri_match_wildcard;
  cfg.max_uri_handlers = sizeof routes / sizeof routes[0];
  cfg.stack_size = 12 * 1024;   // rmTree recursion + FatFs structs
  cfg.lru_purge_enable = true;  // phone apps leave idle keep-alive sockets open
  httpd_handle_t h = nullptr;
  if (httpd_start(&h, &cfg) != ESP_OK) {
    Serial.println("httpd start failed");
    return;
  }
  for (auto &rt : routes) {
    httpd_uri_t u = {};
    u.uri = "/*";
    u.method = rt.method;
    u.handler = rt.handler;
    httpd_register_uri_handler(h, &u);
  }
  Serial.printf("IP %s\nWebDAV ready: http://photodrive.local/\n", WiFi.localIP().toString().c_str());

#ifdef TS_AUTHKEY  // Tailscale: the same WebDAV server is reachable on the device's 100.x.y.z address
  microlink_config_t mc = {};
  mc.auth_key = TS_AUTHKEY;
  mc.device_name = "photodrive";
  ml = microlink_init(&mc);
  if (!ml || microlink_start(ml) != ESP_OK) Serial.println("Tailscale (MicroLink) start failed");
#endif
}

void loop() {  // esp_http_server serves from its own task
  delay(1000);
#ifdef TS_AUTHKEY
  static uint32_t shown;  // print the tailnet address whenever it (re)connects
  uint32_t ip = ml && microlink_is_connected(ml) ? microlink_get_vpn_ip(ml) : 0;
  if (ip != shown) {
    char s[16];
    microlink_ip_to_str(ip, s);
    if (ip) Serial.printf("Tailscale connected: http://%s/\n", s);
    shown = ip;
  }
#endif
}
