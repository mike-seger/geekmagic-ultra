#include "files.h"

#include <LittleFS.h>

#include "config.h"
#include "style.h"
#include "ui.h"

static const size_t FPATH_MAX = 80;
static ESP8266WebServer* g_srv = nullptr;
extern volatile bool g_need_full_redraw;

static void reply(int code, const char* msg) { g_srv->send(code, "text/plain", msg); }

static bool path_in_dir(const char* p, const char* dir) {
  size_t n = strlen(dir);
  return !strncmp(p, dir, n) && (p[n] == 0 || p[n] == '/');
}

static bool is_offload_asset(const char* p) {
  if (!strcmp(p, "/apps/weather/icons/alt_icons.bin")) return true;
  if (path_in_dir(p, "/apps/common/fonts")) return true;
  if (path_in_dir(p, "/apps/weather/fonts")) return true;
  return !strcmp(p, "/icons/alt_icons.bin") || !strcmp(p, "/fonts/AutomateRegular.vlw") ||
         !strcmp(p, "/fonts/AutomateLight.vlw") || !strcmp(p, "/fonts/AutomataRegular.vlw") ||
         !strcmp(p, "/fonts/AutomataLight.vlw") || !strcmp(p, "/fonts/Digital7Mono.vlw");
}

// Runtime settings, stock boot fonts and weather-app assets are protected.
static bool is_protected(const char* p) {
  if (!strcmp(p, "/")) return true;
  if (!strcmp(p, "/alt.json") || !strcmp(p, "/alt_boot") || !strcmp(p, "/city.json") ||
      !strcmp(p, "/config.json") || !strcmp(p, "/lon.json") || !strcmp(p, "/style.json") ||
      !strcmp(p, "/unit.json") || !strcmp(p, "/brt.json") || !strcmp(p, "/timebrt.json") ||
      !strcmp(p, "/w_i.json")) {
    return true;
  }
  if (path_in_dir(p, "/config")) return true;
  if (!strcmp(p, "/Alibaba20.vlw") || !strcmp(p, "/apps.vlw")) return true;
  if (path_in_dir(p, "/apps/common/fonts") || path_in_dir(p, "/apps/weather/icons")) {
    return true;
  }
  return false;
}

static bool clean_path(const String& in, char* out, size_t cap) {
  const char* s = in.c_str();
  size_t len = in.length();
  if (!len || s[0] != '/' || len >= cap) return false;
  while (len > 1 && s[len - 1] == '/') len--;
  if (len == 1) {
    out[0] = '/';
    out[1] = 0;
    return true;
  }
  size_t o = 0;
  out[o++] = '/';
  size_t i = 1;
  while (i < len) {
    size_t start = i;
    while (i < len && s[i] != '/') i++;
    size_t seg = i - start;
    if (!seg) return false;
    if ((seg == 1 && s[start] == '.') ||
        (seg == 2 && s[start] == '.' && s[start + 1] == '.')) {
      return false;
    }
    if (o + seg + 1 >= cap) return false;
    if (o > 1) out[o++] = '/';
    for (size_t j = 0; j < seg; j++) {
      unsigned char c = (unsigned char)s[start + j];
      if (c < 0x20 || c == 0x7F || c == '\\' || c == '"') return false;
      out[o++] = (char)c;
    }
    if (i < len) i++;
  }
  out[o] = 0;
  return true;
}

static bool join_path(const char* dir, const char* name, char* out, size_t cap) {
  int n = !strcmp(dir, "/") ? snprintf(out, cap, "/%s", name)
                            : snprintf(out, cap, "%s/%s", dir, name);
  return n > 0 && (size_t)n < cap;
}

static bool arg_path(const char* name, char* out) {
  return clean_path(g_srv->arg(name), out, FPATH_MAX);
}

static bool ensure_parent_dir(const char* path) {
  char tmp[FPATH_MAX];
  strncpy(tmp, path, sizeof(tmp) - 1);
  tmp[sizeof(tmp) - 1] = 0;
  char* last = strrchr(tmp, '/');
  if (!last || last == tmp) return true;
  *last = 0;
  for (char* p = tmp + 1;; p++) {
    if (*p == '/' || *p == 0) {
      char save = *p;
      *p = 0;
      if (!LittleFS.exists(tmp) && !LittleFS.mkdir(tmp)) return false;
      if (!save) break;
      *p = save;
    }
  }
  return true;
}

static bool find_child(const char* path, char* out, size_t cap) {
  Dir dir = LittleFS.openDir(path);
  while (dir.next()) {
    String name = dir.fileName();
    if (!name.length()) continue;
    if (join_path(path, name.c_str(), out, cap)) return true;
  }
  return false;
}

static bool remove_tree(const char* path, uint8_t depth = 0) {
  if (depth >= 8) return false;
  File f = LittleFS.open(path, "r");
  if (f) {
    bool is_dir = f.isDirectory();
    f.close();
    if (!is_dir) return LittleFS.remove(path);
  }
  for (uint16_t guard = 0; guard < 400; guard++) {
    char child[FPATH_MAX];
    if (!find_child(path, child, sizeof(child))) break;
    if (!remove_tree(child, depth + 1)) return false;
  }
  return !LittleFS.exists(path) || LittleFS.remove(path);
}

static bool clear_root() {
  for (uint16_t guard = 0; guard < 400; guard++) {
    char child[FPATH_MAX];
    if (!find_child("/", child, sizeof(child))) return true;
    if (!remove_tree(child)) return false;
  }
  return false;
}

// Unlink through the filesystem root: LittleFS::remove() also deletes empty
// parent directories, which would remove a folder when deleting its last file.
static bool trash_remove(const char* path) {
  const char* tmp = "/.fs_del_tmp";
  if (!strcmp(path, tmp)) return remove_tree(path);
  if (LittleFS.exists(tmp) && !remove_tree(tmp)) return false;
  if (!LittleFS.rename(path, tmp)) return false;
  return remove_tree(tmp);
}

static void append_json_name(String& out, const char* s) {
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') {
      out += '\\';
      out += (char)c;
    } else {
      out += (char)(c < 0x20 ? ' ' : c);
    }
  }
}

static void handle_list() {
  if (!g_fs_ok) return reply(500, "No FS");
  String req = g_srv->hasArg("path") ? g_srv->arg("path") : String("/");
  char path[FPATH_MAX];
  if (!clean_path(req, path, sizeof(path)) || !LittleFS.exists(path)) {
    return reply(404, "Not found");
  }
  FSInfo fi;
  if (!LittleFS.info(fi)) return reply(500, "FS info failed");
  uint32_t free_b = fi.totalBytes > fi.usedBytes ? fi.totalBytes - fi.usedBytes : 0;
  bool locked = strcmp(path, "/") && is_protected(path);
  String out;
  out.reserve(2048);
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"t\":%u,\"u\":%u,\"f\":%u,\"l\":%d,\"e\":[",
           (unsigned)fi.totalBytes, (unsigned)fi.usedBytes, (unsigned)free_b, locked ? 1 : 0);
  out += buf;
  bool first = true;
  Dir dir = LittleFS.openDir(path);
  uint16_t count = 0;
  while (dir.next() && count < 200) {
    String name = dir.fileName();
    if (!name.length()) continue;
    char child[FPATH_MAX];
    if (!join_path(path, name.c_str(), child, sizeof(child))) continue;
    bool is_dir = dir.isDirectory();
    bool locked_entry = is_protected(child);
    snprintf(buf, sizeof(buf), "%s{\"n\":\"", first ? "" : ",");
    out += buf;
    append_json_name(out, name.c_str());
    snprintf(buf, sizeof(buf), "\",\"d\":%d,\"s\":%u,\"x\":%d}", is_dir ? 1 : 0,
             is_dir ? 0u : (unsigned)dir.fileSize(), locked_entry ? 1 : 0);
    out += buf;
    first = false;
    count++;
  }
  out += "]}";
  g_srv->send(200, "application/json", out);
}

static void handle_download() {
  if (!g_fs_ok) return reply(500, "No FS");
  char path[FPATH_MAX];
  if (!arg_path("path", path)) return reply(400, "Bad path");
  File f = LittleFS.open(path, "r");
  if (!f) return reply(404, "Not found");
  const char* base = strrchr(path, '/');
  base = base ? base + 1 : path;
  g_srv->sendHeader("Content-Disposition", String("attachment; filename=\"") + base + "\"");
  g_srv->send(200, "application/octet-stream", f, f.size());
  f.close();
}

static void handle_view() {
  if (!g_fs_ok) return reply(500, "No FS");
  char path[FPATH_MAX];
  if (!arg_path("path", path)) return reply(400, "Bad path");
  File f = LittleFS.open(path, "r");
  if (!f) return reply(404, "Not found");
  if (f.isDirectory()) {
    f.close();
    return reply(400, "Bad path");
  }
  g_srv->send(200, "text/plain; charset=utf-8", f, f.size());
  f.close();
}

static bool g_up_ok = false;
static char g_up_path[FPATH_MAX];
static File g_up_file;
static const char* UP_TMP = "/.fs_up_tmp";

static void handle_upload_upload() {
  HTTPUpload& up = g_srv->upload();
  if (up.status == UPLOAD_FILE_START) {
    if (g_up_file) g_up_file.close();
    g_up_ok = false;
    char path[FPATH_MAX];
    if (!arg_path("path", path) || !strcmp(path, "/")) return;
    // Missing protected assets may be installed once; existing ones need an explicit asset update.
    if (is_protected(path) && LittleFS.exists(path) &&
        !(g_srv->arg("install") == "1" && is_offload_asset(path))) {
      return;
    }
    strncpy(g_up_path, path, sizeof(g_up_path) - 1);
    g_up_path[sizeof(g_up_path) - 1] = 0;
    if (LittleFS.exists(UP_TMP)) LittleFS.remove(UP_TMP);
    g_up_file = LittleFS.open(UP_TMP, "w");
    if (!g_up_file) return;
    g_up_ok = true;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!g_up_ok) return;
    if (g_up_file.write(up.buf, up.currentSize) != up.currentSize) {
      g_up_file.close();
      g_up_ok = false;
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (g_up_file) g_up_file.close();
    if (up.status == UPLOAD_FILE_ABORTED) g_up_ok = false;
  }
  yield();
}

static void handle_upload_done() {
  if (!g_up_ok) {
    if (LittleFS.exists(UP_TMP)) LittleFS.remove(UP_TMP);
    return reply(400, "Failed");
  }
  bool ok = ensure_parent_dir(g_up_path) && LittleFS.rename(UP_TMP, g_up_path);
  if (!ok && LittleFS.exists(UP_TMP)) LittleFS.remove(UP_TMP);
  if (ok) ui_request_full_redraw(3000);
  reply(ok ? 200 : 500, ok ? "Uploaded" : "Failed");
  g_up_ok = false;
}

static uint8_t s_tar_hdr[512];
static uint8_t s_tar_buf[1024];

static void tar_set_octal(uint8_t* p, size_t len, uint32_t v) {
  char tmp[16];
  snprintf(tmp, sizeof(tmp), "%0*o", (int)(len - 1), v);
  memcpy(p, tmp, len - 1);
  p[len - 1] = 0;
}

static void tar_make_header(const char* name, uint32_t size, bool is_dir) {
  memset(s_tar_hdr, 0, 512);
  size_t nlen = strlen(name);
  if (nlen > 99) nlen = 99;
  memcpy(s_tar_hdr, name, nlen);
  if (is_dir && nlen && name[nlen - 1] != '/') s_tar_hdr[nlen++] = '/';
  tar_set_octal(s_tar_hdr + 100, 8, is_dir ? 0755 : 0644);
  tar_set_octal(s_tar_hdr + 108, 8, 0);
  tar_set_octal(s_tar_hdr + 116, 8, 0);
  tar_set_octal(s_tar_hdr + 124, 12, size);
  tar_set_octal(s_tar_hdr + 136, 12, 0);
  memset(s_tar_hdr + 148, ' ', 8);
  s_tar_hdr[156] = is_dir ? '5' : '0';
  memcpy(s_tar_hdr + 257, "ustar", 6);
  memcpy(s_tar_hdr + 263, "00", 2);
  uint32_t sum = 0;
  for (uint16_t i = 0; i < 512; i++) sum += s_tar_hdr[i];
  char csum[8];
  snprintf(csum, sizeof(csum), "%06o", sum);
  memcpy(s_tar_hdr + 148, csum, 6);
  s_tar_hdr[154] = 0;
  s_tar_hdr[155] = ' ';
}

static bool tar_write(const uint8_t* data, size_t len) {
  WiFiClient& c = g_srv->client();
  while (len) {
    size_t n = c.write(data, len);
    if (!n) return false;
    data += n;
    len -= n;
    yield();
  }
  return true;
}

static bool tar_rel(const char* rel, const char* name, char* out, size_t cap) {
  int n = !rel[0] ? snprintf(out, cap, "%s", name) : snprintf(out, cap, "%s/%s", rel, name);
  return n > 0 && (size_t)n < cap;
}

static bool tar_walk_size(const char* path, const char* rel, uint32_t& total, uint8_t depth = 0) {
  if (depth >= 8) return false;
  Dir dir = LittleFS.openDir(path);
  while (dir.next()) {
    String name = dir.fileName();
    if (!name.length()) continue;
    char child[FPATH_MAX], relchild[FPATH_MAX];
    if (!join_path(path, name.c_str(), child, sizeof(child)) ||
        !tar_rel(rel, name.c_str(), relchild, sizeof(relchild))) {
      return false;
    }
    if (dir.isDirectory()) {
      total += 512;
      if (!tar_walk_size(child, relchild, total, depth + 1)) return false;
    } else {
      total += 512 + (((uint32_t)dir.fileSize() + 511u) & ~511u);
    }
  }
  return true;
}

static bool tar_walk_write(const char* path, const char* rel, uint8_t depth = 0) {
  if (depth >= 8) return false;
  Dir dir = LittleFS.openDir(path);
  while (dir.next()) {
    String name = dir.fileName();
    if (!name.length()) continue;
    char child[FPATH_MAX], relchild[FPATH_MAX];
    if (!join_path(path, name.c_str(), child, sizeof(child)) ||
        !tar_rel(rel, name.c_str(), relchild, sizeof(relchild))) {
      return false;
    }
    if (dir.isDirectory()) {
      tar_make_header(relchild, 0, true);
      if (!tar_write(s_tar_hdr, 512)) return false;
      if (!tar_walk_write(child, relchild, depth + 1)) return false;
    } else {
      uint32_t size = (uint32_t)dir.fileSize();
      tar_make_header(relchild, size, false);
      if (!tar_write(s_tar_hdr, 512)) return false;
      File f = LittleFS.open(child, "r");
      if (!f) return false;
      uint32_t left = size;
      while (left) {
        size_t want = left < sizeof(s_tar_buf) ? left : sizeof(s_tar_buf);
        size_t got = f.read(s_tar_buf, want);
        if (!got || !tar_write(s_tar_buf, got)) {
          f.close();
          return false;
        }
        left -= got;
      }
      f.close();
      uint32_t pad = (512u - (size & 511u)) & 511u;
      if (pad) {
        memset(s_tar_buf, 0, pad);
        if (!tar_write(s_tar_buf, pad)) return false;
      }
    }
  }
  return true;
}

static void handle_archive() {
  if (!g_fs_ok) return reply(500, "No FS");
  char path[FPATH_MAX];
  if (g_srv->hasArg("path")) {
    if (!arg_path("path", path)) return reply(400, "Bad path");
  } else {
    strcpy(path, "/");
  }
  File f = LittleFS.open(path, "r");
  if (!f) return reply(404, "Not found");
  bool is_dir = f.isDirectory();
  f.close();
  if (!is_dir) return reply(400, "Bad path");
  bool is_root = !strcmp(path, "/");
  const char* base = strrchr(path, '/');
  base = (base && base[1]) ? base + 1 : "littlefs";
  uint32_t total = 1024 + (is_root ? 0 : 512);
  if (!tar_walk_size(path, is_root ? "" : base, total)) return reply(500, "Failed");
  char fname[72];
  snprintf(fname, sizeof(fname), "%s.tar", base);
  g_srv->sendHeader("Content-Disposition", String("attachment; filename=\"") + fname + "\"");
  g_srv->setContentLength(total);
  g_srv->send(200, "application/x-tar", "");
  bool ok = true;
  if (!is_root) {
    tar_make_header(base, 0, true);
    ok = tar_write(s_tar_hdr, 512);
  }
  if (ok) ok = tar_walk_write(path, is_root ? "" : base);
  if (ok) {
    memset(s_tar_buf, 0, sizeof(s_tar_buf));
    tar_write(s_tar_buf, sizeof(s_tar_buf));
  }
}


// ---------------------------------------------------------------- full FS restore

enum RestoreState : uint8_t {
  RESTORE_HEADER = 0,
  RESTORE_DATA,
  RESTORE_PAD,
  RESTORE_DONE,
};

static bool g_restore_active = false;
static bool g_restore_bad = false;
static bool g_restore_cleared = false;
static char g_restore_err[40];
static uint16_t g_restore_files = 0;
static uint16_t g_restore_dirs = 0;
static uint32_t g_restore_bytes = 0;
static uint8_t g_restore_state = RESTORE_HEADER;
static uint16_t g_restore_hdr_len = 0;
static uint32_t g_restore_remaining = 0;
static uint32_t g_restore_pad = 0;
static uint8_t s_restore_hdr[512];
static File g_restore_file;

static void restore_fail(const char* msg) {
  if (g_restore_bad) return;
  g_restore_bad = true;
  snprintf(g_restore_err, sizeof(g_restore_err), "%s", msg);
  if (g_restore_file) g_restore_file.close();
}

static uint32_t tar_octal(const uint8_t* p, size_t n) {
  size_t i = 0;
  while (i < n && (p[i] == ' ' || p[i] == 0)) i++;
  uint32_t v = 0;
  for (; i < n && p[i] >= '0' && p[i] <= '7'; i++) v = (v << 3) | (uint32_t)(p[i] - '0');
  return v;
}

static bool tar_zero_header(const uint8_t* h) {
  for (uint16_t i = 0; i < 512; i++) {
    if (h[i]) return false;
  }
  return true;
}

static bool tar_checksum_ok(const uint8_t* h) {
  uint32_t stored = tar_octal(h + 148, 8);
  uint32_t sum = 0;
  int32_t ssum = 0;
  for (uint16_t i = 0; i < 512; i++) {
    uint8_t c = (i >= 148 && i < 156) ? (uint8_t)' ' : h[i];
    sum += c;
    ssum += (int8_t)c;
  }
  return stored == sum || (int32_t)stored == ssum;
}

static void tar_name(const uint8_t* h, char* out, size_t cap) {
  char name[101];
  char prefix[156];
  memcpy(name, h, 100);
  name[100] = 0;
  memcpy(prefix, h + 345, 155);
  prefix[155] = 0;
  if (prefix[0]) snprintf(out, cap, "%s/%s", prefix, name);
  else snprintf(out, cap, "%s", name);
}

static bool restore_norm_path(const char* raw, char* out) {
  const char* p = raw;
  while (!strncmp(p, "./", 2)) p += 2;
  while (*p == '/') p++;
  size_t len = strlen(p);
  while (len && p[len - 1] == '/') len--;
  if (!len) {
    out[0] = 0;
    return true;
  }
  if (len + 1 >= FPATH_MAX) return false;
  char buf[FPATH_MAX];
  buf[0] = '/';
  memcpy(buf + 1, p, len);
  buf[len + 1] = 0;
  return clean_path(String(buf), out, FPATH_MAX);
}

static bool restore_clear_fs() {
  if (g_restore_cleared) return true;
  if (!clear_root()) {
    restore_fail("Clear failed");
    return false;
  }
  g_restore_cleared = true;
  return true;
}

static void restore_process_header() {
  if (tar_zero_header(s_restore_hdr)) {
    g_restore_state = RESTORE_DONE;
    g_restore_hdr_len = 0;
    return;
  }
  if (!tar_checksum_ok(s_restore_hdr)) {
    restore_fail("Bad tar");
    return;
  }
  uint8_t type = s_restore_hdr[156];
  bool is_file = (type == 0 || type == '0');
  bool is_dir = (type == '5');
  uint32_t size = tar_octal(s_restore_hdr + 124, 12);
  g_restore_hdr_len = 0;
  if (is_file || is_dir) {
    char raw[256];
    char path[FPATH_MAX];
    tar_name(s_restore_hdr, raw, sizeof(raw));
    if (!restore_norm_path(raw, path)) {
      restore_fail("Bad path");
      return;
    }
    if (path[0]) {
      if (!restore_clear_fs()) return;
      if (is_dir) {
        if (!LittleFS.exists(path)) {
          if (!LittleFS.mkdir(path)) {
            restore_fail("Mkdir failed");
            return;
          }
        } else {
          File ex = LittleFS.open(path, "r");
          bool ok = ex && ex.isDirectory();
          if (ex) ex.close();
          if (!ok) {
            restore_fail("Path conflict");
            return;
          }
        }
        g_restore_dirs++;
      } else {
        if (LittleFS.exists(path)) {
          File ex = LittleFS.open(path, "r");
          bool is_dir_ex = ex && ex.isDirectory();
          if (ex) ex.close();
          if (is_dir_ex) {
            restore_fail("Path conflict");
            return;
          }
        }
        if (!ensure_parent_dir(path)) {
          restore_fail("Mkdir failed");
          return;
        }
        g_restore_file = LittleFS.open(path, "w");
        if (!g_restore_file) {
          restore_fail("Open failed");
          return;
        }
        g_restore_files++;
      }
    }
  }
  g_restore_pad = (512u - (size & 511u)) & 511u;
  if (size) {
    g_restore_remaining = size;
    g_restore_state = RESTORE_DATA;
  } else {
    if (g_restore_file) g_restore_file.close();
    g_restore_state = RESTORE_HEADER;
  }
}

static void restore_feed_tar(const uint8_t* data, size_t len) {
  while (len && !g_restore_bad && g_restore_state != RESTORE_DONE) {
    if (g_restore_state == RESTORE_HEADER) {
      if (g_restore_hdr_len == 0 && len >= 2 && data[0] == 0x1F && data[1] == 0x8B) {
        restore_fail("tgz: use web UI");
        return;
      }
      size_t need = 512 - g_restore_hdr_len;
      size_t take = len < need ? len : need;
      memcpy(s_restore_hdr + g_restore_hdr_len, data, take);
      g_restore_hdr_len += take;
      data += take;
      len -= take;
      if (g_restore_hdr_len == 512) restore_process_header();
    } else if (g_restore_state == RESTORE_DATA) {
      size_t take = len < g_restore_remaining ? len : g_restore_remaining;
      if (g_restore_file && take) {
        if (g_restore_file.write(data, take) != take) {
          restore_fail("Write failed");
          return;
        }
      }
      g_restore_bytes += take;
      g_restore_remaining -= take;
      data += take;
      len -= take;
      if (!g_restore_remaining) {
        if (g_restore_file) g_restore_file.close();
        g_restore_state = g_restore_pad ? RESTORE_PAD : RESTORE_HEADER;
      }
    } else if (g_restore_state == RESTORE_PAD) {
      size_t take = len < g_restore_pad ? len : g_restore_pad;
      data += take;
      len -= take;
      g_restore_pad -= take;
      if (!g_restore_pad) g_restore_state = RESTORE_HEADER;
    }
  }
}

static void handle_restore_upload() {
  HTTPUpload& up = g_srv->upload();
  if (up.status == UPLOAD_FILE_START) {
    if (g_restore_file) g_restore_file.close();
    g_restore_active = true;
    g_restore_bad = false;
    g_restore_cleared = false;
    g_restore_err[0] = 0;
    g_restore_files = 0;
    g_restore_dirs = 0;
    g_restore_bytes = 0;
    g_restore_state = RESTORE_HEADER;
    g_restore_hdr_len = 0;
    g_restore_remaining = 0;
    g_restore_pad = 0;
    if (!g_fs_ok) restore_fail("No FS");
    else if (g_srv->arg("confirm") != "replace") restore_fail("confirm=replace");
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!g_restore_active || g_restore_bad) return;
    if (up.currentSize) restore_feed_tar(up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    restore_fail("Aborted");
  }
  yield();
}

static void handle_restore_done() {
  g_srv->sendHeader("Connection", "close");
  char msg[72];
  bool ok = g_restore_active && !g_restore_bad && g_restore_state == RESTORE_DONE &&
            !g_restore_file && (g_restore_files || g_restore_dirs) && g_restore_hdr_len == 0;
  if (!ok && g_restore_active && !g_restore_bad) restore_fail("Truncated tar");
  if (ok) {
    config_load();
    style_load();
    g_need_full_redraw = true;
    snprintf(msg, sizeof(msg), "Restored %u files, %u folders", g_restore_files, g_restore_dirs);
    reply(200, msg);
  } else {
    snprintf(msg, sizeof(msg), "Restore failed: %s",
             (g_restore_active && g_restore_bad && g_restore_err[0]) ? g_restore_err : "Bad archive");
    reply(400, msg);
  }
  g_restore_active = false;
  g_restore_bad = false;
}

static void handle_post() {
  if (!g_fs_ok) return reply(500, "No FS");
  const char* op = g_srv->arg("op").c_str();
  char a[FPATH_MAX], b[FPATH_MAX];
  if (!strcmp(op, "mkdir")) {
    if (!arg_path("path", a) || !strcmp(a, "/")) return reply(400, "Bad path");
    if (is_protected(a)) return reply(403, "Protected");
    if (LittleFS.exists(a)) return reply(409, "Exists");
    return reply(LittleFS.mkdir(a) ? 200 : 500, LittleFS.exists(a) ? "Created" : "Failed");
  }
  if (!strcmp(op, "rename")) {
    if (!arg_path("from", a) || !arg_path("to", b) || !strcmp(a, "/") || !strcmp(b, "/")) {
      return reply(400, "Bad path");
    }
    if (is_protected(a) || is_protected(b)) return reply(403, "Protected");
    if (!LittleFS.exists(a)) return reply(404, "Not found");
    if (LittleFS.exists(b)) return reply(409, "Exists");
    size_t flen = strlen(a);
    if (!strncmp(b, a, flen) && b[flen] == '/') return reply(400, "Bad move");
    bool ok = LittleFS.rename(a, b);
    return reply(ok ? 200 : 500, ok ? "Moved" : "Failed");
  }
  if (!strcmp(op, "delete")) {
    if (!arg_path("path", a) || !strcmp(a, "/")) return reply(400, "Bad path");
    if (is_protected(a)) return reply(403, "Protected");
    if (!LittleFS.exists(a)) return reply(404, "Not found");
    bool ok = trash_remove(a);
    return reply(ok ? 200 : 500, ok ? "Deleted" : "Failed");
  }
  reply(400, "Bad op");
}

void files_register(ESP8266WebServer& server) {
  g_srv = &server;
  server.on("/api/files", HTTP_GET, handle_list);
  server.on("/api/file", HTTP_GET, handle_download);
  server.on("/api/file/view", HTTP_GET, handle_view);
  server.on("/api/files/upload", HTTP_POST, handle_upload_done, handle_upload_upload);
  server.on("/api/files", HTTP_POST, handle_post);
  server.on("/api/files/archive", HTTP_GET, handle_archive);
  server.on("/api/files/restore", HTTP_POST, handle_restore_done, handle_restore_upload);
}
