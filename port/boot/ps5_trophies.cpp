#include "ps5_trophies.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace ps5 {
namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

fs::path g_earned, g_mirror;
std::map<uint32_t, uint32_t> g_new_id;  // the game's id -> 1, 2, 3...

uint32_t Get16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
uint32_t Get32(const uint8_t* p) { return Get16(p) << 16 | Get16(p + 2); }
uint64_t Get64(const uint8_t* p) { return uint64_t(Get32(p)) << 32 | Get32(p + 4); }
void Put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }
void Put32(uint8_t* p, uint32_t v) { Put16(p, v >> 16), Put16(p + 2, v); }

// Numbers the achievements of the XDBF's table (section 1, "XACH": 14 bytes of
// header, then 36 per achievement, the id first) from 1, in the order of ids.
bool Renumber(Bytes& db) {
  if (db.size() < 24 || std::memcmp(db.data(), "XDBF", 4) != 0) return false;
  const size_t entries = Get32(&db[8]), used = Get32(&db[12]), free_entries = Get32(&db[16]);
  const size_t data = 24 + entries * 18 + free_entries * 8;
  if (used > entries || data > db.size()) return false;
  for (size_t i = 0; i < used; ++i) {
    const uint8_t* e = &db[24 + i * 18];
    if (Get16(e) != 1 || Get64(e + 2) != 0x58414348) continue;  // "XACH"
    const size_t at = data + Get32(e + 10), length = Get32(e + 14);
    if (length < 14 || at + length > db.size()) return false;
    const size_t count = std::min<size_t>(Get16(&db[at + 12]), (length - 14) / 36);
    std::vector<uint32_t> ids;
    for (size_t a = 0; a < count; ++a) ids.push_back(Get16(&db[at + 14 + a * 36]));
    std::sort(ids.begin(), ids.end());
    g_new_id.clear();
    for (size_t a = 0; a < ids.size(); ++a) g_new_id[ids[a]] = uint32_t(a + 1);
    for (size_t a = 0; a < count; ++a) {
      uint8_t* id = &db[at + 14 + a * 36];
      Put16(id, g_new_id[Get16(id)]);
    }
    return !ids.empty();
  }
  return false;
}

// An executable with nothing but what a reader of achievements looks at: the
// title id and an uncompressed, unencrypted image holding the XDBF.
Bytes SmallXex(uint32_t title_id, const Bytes& db) {
  constexpr size_t kImage = 0x400, kSecurity = 0x100, kFormat = 0x40, kExecution = 0x50;
  Bytes x(kImage + 16 + db.size(), 0);
  std::memcpy(x.data(), "XEX2", 4);
  Put32(&x[8], kImage);
  Put32(&x[16], kSecurity);
  Put32(&x[20], 2);
  Put32(&x[24], 0x3FF);
  Put32(&x[28], kFormat);
  Put32(&x[32], 0x40006);
  Put32(&x[36], kExecution);
  Put32(&x[kFormat], 8);
  Put32(&x[kExecution + 12], title_id);
  Put32(&x[kSecurity + 4], uint32_t(16 + db.size()));
  x[kImage] = 'M';
  x[kImage + 1] = 'Z';
  std::copy(db.begin(), db.end(), x.begin() + kImage + 16);
  return x;
}

Bytes ReadFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Written only when it differs: RecompTrophy watches the file's time.
bool WriteIfChanged(const fs::path& path, const Bytes& content) {
  std::error_code error;
  if (fs::exists(path, error) && ReadFile(path) == content) return true;
  fs::create_directories(path.parent_path(), error);
  fs::path temp = path;
  temp += ".new";
  std::ofstream out(temp, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(content.data()), std::streamsize(content.size()));
  out.close();
  if (!out) return false;
  fs::rename(temp, path, error);
  return !error;
}

void Mirror() {
  std::ifstream in(g_earned);
  std::string line, out;
  uint32_t id = 0;
  while (std::getline(in, line)) {
    unsigned n = 0;
    unsigned long long time = 0;
    if (std::sscanf(line.c_str(), "[unlocked.%u]", &n) == 1) {
      id = g_new_id.count(n) ? g_new_id[n] : 0;
    } else if (id && std::sscanf(line.c_str(), " filetime = %llu", &time) == 1) {
      out += "[unlocked." + std::to_string(id) + "]\nfiletime = " + std::to_string(time) + "\n";
      id = 0;
    }
  }
  WriteIfChanged(g_mirror, Bytes(out.begin(), out.end()));
}

}  // namespace

bool StartTrophies(const fs::path& title, uint32_t title_id, const uint8_t* xdbf, size_t size) {
  Bytes db(xdbf, xdbf + size);
  if (!Renumber(db)) return false;
  char name[16];
  std::snprintf(name, sizeof(name), "%08X.toml", title_id);
  g_earned = title / "UserData" / "achievements" / name;
  g_mirror = title / "UserData" / "trophies" / "achievements" / name;
  if (!WriteIfChanged(title / "UserData" / "giants" / "game" / "default.xex",
                      SmallXex(title_id, db)))
    return false;
  Mirror();
  return true;
}

void UpdateTrophies() {
  if (g_earned.empty()) return;
  static std::chrono::steady_clock::time_point next;
  const auto now = std::chrono::steady_clock::now();
  if (now < next) return;
  next = now + std::chrono::seconds(2);
  Mirror();
}

}  // namespace ps5
