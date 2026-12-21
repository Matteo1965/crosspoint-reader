#if HU_METALIO_MP3
#include "Mp3PlaybackStore.h"

#include <FsHelpers.h>
#include <HalStorage.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace {
constexpr char DIR[] = "/.crosspoint/audio";
constexpr char VOLUME[] = "/.crosspoint/audio/volume";
constexpr char LAST_TRACK[] = "/.crosspoint/audio/last";
constexpr uint32_t LAST_MAGIC = 0x3250334d;  // MP32
constexpr size_t MAX_TRACK_PATH = 1024;
struct LastRecord {
  uint64_t bytes;
  uint32_t magic, modified, flags, pathLength;
};
constexpr uint32_t MAGIC = 0x3150334d; // MP31
struct Position {
  uint64_t bytes;
  uint32_t magic, modified, seconds, pathLength;
};
std::string hashedPath(const std::string& path, const char* extension) {
  uint64_t hash = 14695981039346656037ULL;
  for (unsigned char c : path) hash = (hash ^ c) * 1099511628211ULL;
  char name[64];
  snprintf(name, sizeof(name), "%s/%016llx.%s", DIR, static_cast<unsigned long long>(hash), extension);
  return name;
}

bool identity(const std::string& path, Position& pos) {
  HalFile source;
  if (!Storage.openFileForRead("MP3", path, source) || source.isDirectory()) return false;
  pos = {source.fileSize64(), MAGIC, source.modificationTime(), 0, static_cast<uint32_t>(path.size())};
  return true;
}

bool writeState(const std::string& path, const void* data, size_t count, const std::string& extra = {}) {
  if (!Storage.ensureDirectoryExists("/.crosspoint") || !Storage.ensureDirectoryExists(DIR)) return false;
  const std::string tmp = path + ".tmp";
  HalFile out;
  if (!Storage.openFileForWrite("MP3", tmp, out)) return false;
  bool ok = out.write(data, count) == count && (extra.empty() || out.write(extra.data(), extra.size()) == extra.size());
  ok = out.close() && ok;
  if (ok) ok = Storage.replaceFile(tmp.c_str(), path.c_str());
  if (!ok) Storage.remove(tmp.c_str());
  return ok;
}
bool orderedBefore(const std::string& a, const std::string& b) {
  if (FsHelpers::naturalLess(a, b)) return true;
  if (FsHelpers::naturalLess(b, a)) return false;
  return a < b;
}
std::string trackFolder(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  return slash == 0 ? "/" : path.substr(0, slash);
}
Mp3PlaybackStore::LastTrack loadTrackRecord(const char* recordPath) {
  HalFile in;
  if (!Storage.exists(recordPath) || !Storage.openFileForRead("MP3", recordPath, in)) return {};
  LastRecord record{};
  if (in.read(&record, sizeof(record)) != static_cast<int>(sizeof(record)) ||
      record.magic != LAST_MAGIC || record.flags > 3 || record.pathLength == 0 ||
      record.pathLength > MAX_TRACK_PATH || in.fileSize64() != sizeof(record) + record.pathLength) return {};
  std::string path(record.pathLength, '\0');
  if (in.read(path.data(), path.size()) != static_cast<int>(path.size()) ||
      path.front() != '/' || path.find('\0') != std::string::npos ||
      !FsHelpers::checkFileExtension(std::string_view(path), ".mp3")) return {};
  in.close();
  Position expected{};
  if (!identity(path, expected) || expected.bytes != record.bytes || expected.modified != record.modified) return {};
  return {std::move(path), (record.flags & 1u) != 0, (record.flags & 2u) != 0};
}
}  // namespace

namespace Mp3PlaybackStore {
LastTrack loadLastTrack() { return loadTrackRecord(LAST_TRACK); }

LastTrack loadBookLastTrack(const std::string& folder) {
  auto last = loadLastTrack();
  if (!last.path.empty() && trackFolder(last.path) == folder) return last;
  last = loadTrackRecord(hashedPath(folder, "book").c_str());
  if (!last.path.empty() && trackFolder(last.path) == folder) return last;
  return {};
}


bool saveLastTrack(const std::string& path, bool active, bool bluetooth) {
  if (path.empty() || path.size() > MAX_TRACK_PATH || path.front() != '/' ||
      !FsHelpers::checkFileExtension(std::string_view(path), ".mp3")) return false;
  Position pos{};
  if (!identity(path, pos)) return false;
  const auto folder = trackFolder(path);
  const auto previous = loadLastTrack();
  if (!previous.path.empty() && trackFolder(previous.path) != folder) {
    // Migrate the 077 global record (or repair a missed book write) before replacing it.
    const auto previousFolder = trackFolder(previous.path);
    const auto previousKey = hashedPath(previousFolder, "book");
    const auto recorded = loadTrackRecord(previousKey.c_str());
    Position old{};
    if ((recorded.path != previous.path || recorded.active != previous.active ||
         recorded.bluetooth != previous.bluetooth) && identity(previous.path, old)) {
      const LastRecord oldRecord{old.bytes, LAST_MAGIC, old.modified,
                                 (previous.active ? 1u : 0u) | (previous.bluetooth ? 2u : 0u), old.pathLength};
      writeState(previousKey, &oldRecord, sizeof(oldRecord), previous.path);
    }
  }
  const LastRecord record{pos.bytes, LAST_MAGIC, pos.modified,
                          (active ? 1u : 0u) | (bluetooth ? 2u : 0u), pos.pathLength};
  const bool saved = writeState(LAST_TRACK, &record, sizeof(record), path);
  // Keep the global wake/resume record authoritative; a failed per-book
  // checkpoint must not prevent playback or disarming the wake record.
  if (saved) writeState(hashedPath(folder, "book"), &record, sizeof(record), path);
  return saved;
}

uint32_t loadPosition(const std::string& path) {
  Position expected{};
  if (!identity(path, expected)) return 0;
  HalFile in;
  const auto stored = hashedPath(path, "pos");
  if (!Storage.exists(stored.c_str()) || !Storage.openFileForRead("MP3", stored, in)) return 0;
  Position saved{};
  if (in.read(&saved, sizeof(saved)) != static_cast<int>(sizeof(saved)) || saved.magic != MAGIC ||
      saved.bytes != expected.bytes || saved.modified != expected.modified ||
      saved.pathLength != expected.pathLength || in.fileSize64() != sizeof(saved) + saved.pathLength) return 0;
  // Validate full path too, so a hash collision cannot restore a different track.
  char chunk[64];
  for (size_t i = 0; i < path.size();) {
    const size_t count = std::min(sizeof(chunk), path.size() - i);
    if (in.read(chunk, count) != static_cast<int>(count) || std::memcmp(chunk, path.data() + i, count)) return 0;
    i += count;
  }
  return saved.seconds;
}

bool savePosition(const std::string& path, uint32_t seconds) {
  Position pos{};
  if (!identity(path, pos)) return false;
  pos.seconds = seconds;
  return writeState(hashedPath(path, "pos"), &pos, sizeof(pos), path);
}

uint8_t loadVolume() {
  HalFile file;
  uint8_t level = 50;
  if (!Storage.exists(VOLUME) || !Storage.openFileForRead("MP3", VOLUME, file) || file.read(&level, 1) != 1 || level > 100) return 50;
  return level;
}

bool saveVolume(uint8_t level) { return writeState(VOLUME, &level, 1); }

static std::string adjacentTrack(const std::string& path, bool forward) {
  const size_t slash = path.find_last_of('/');
  const std::string folder = slash == std::string::npos ? "/" : path.substr(0, slash + 1);
  const std::string current = path.substr(slash == std::string::npos ? 0 : slash + 1);
  auto dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return {};
  std::string adjacent;
  char name[500];
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (file.isDirectory() || !file.getName(name, sizeof(name))) continue;
    if (name[0] == '.' || !FsHelpers::checkFileExtension(std::string_view{name}, ".mp3")) continue;
    const std::string entry(name);
    const bool eligible = forward ? orderedBefore(current, entry) : orderedBefore(entry, current);
    if (eligible && (adjacent.empty() || (forward ? orderedBefore(entry, adjacent) : orderedBefore(adjacent, entry)))) {
      adjacent = entry;
    }
  }
  return adjacent.empty() ? std::string{} : folder + adjacent;
}

std::string nextTrack(const std::string& path) { return adjacentTrack(path, true); }
std::string previousTrack(const std::string& path) { return adjacentTrack(path, false); }
ChapterPage chapterPage(const std::string& path, const std::string& anchor, PageDirection direction, size_t limit) {
  ChapterPage page;
  limit = std::min(limit, CHAPTER_PAGE_SIZE);
  if (!limit) return page;
  const auto slash = path.find_last_of('/');
  const std::string folder = slash == std::string::npos ? "/" : path.substr(0, slash + 1);
  auto dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return page;
  const bool backwards = direction == PageDirection::Before;
  const auto comesFirst = [&](const std::string& a, const std::string& b) {
    return backwards ? orderedBefore(b, a) : orderedBefore(a, b);
  };
  bool overflow = false;
  bool opposite = false;
  char name[500];
  std::string entry;
  entry.reserve(sizeof(name) - 1);
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (file.isDirectory() || !file.getName(name, sizeof(name))) continue;
    if (name[0] == '.' || !FsHelpers::checkFileExtension(std::string_view{name}, ".mp3")) continue;
    entry.assign(name);
    if (!comesFirst(anchor, entry) && !(direction == PageDirection::FromAnchor && entry == anchor)) {
      opposite = true;
      continue;
    }
    size_t i = 0;
    while (i < page.count && comesFirst(page.names[i], entry)) ++i;
    if (page.count == limit) overflow = true;
    if (i == limit) continue;
    if (page.count < limit) ++page.count;
    std::rotate(page.names.begin() + i, page.names.begin() + page.count - 1, page.names.begin() + page.count);
    page.names[i] = entry;
  }
  if (backwards) std::reverse(page.names.begin(), page.names.begin() + page.count);
  page.hasPrevious = backwards ? overflow : opposite;
  page.hasNext = backwards ? opposite : overflow;
  return page;
}
static bool hasDirectMp3(const std::string& folder) {
  auto dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return false;
  char name[500];
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (!file.isDirectory() && file.getName(name, sizeof(name)) && name[0] != '.' &&
        FsHelpers::checkFileExtension(std::string_view{name}, ".mp3")) return true;
  }
  return false;
}

BookPage bookPage(const std::string& anchor, PageDirection direction) {
  BookPage page;
  const bool backwards = direction == PageDirection::Before;
  const auto comesFirst = [&](const std::string& a, const std::string& b) {
    return backwards ? orderedBefore(b, a) : orderedBefore(a, b);
  };
  bool overflow = false;
  size_t opposite = 0;
  const auto addFolder = [&](const std::string& folder) {
    if (!hasDirectMp3(folder)) return;
    ++page.total;
    if (!comesFirst(anchor, folder) && !(direction == PageDirection::FromAnchor && folder == anchor)) {
      ++opposite;
      return;
    }
    size_t i = 0;
    while (i < page.count && comesFirst(page.books[i].folder, folder)) ++i;
    if (page.count == BOOK_PAGE_SIZE) overflow = true;
    if (i == BOOK_PAGE_SIZE) return;
    if (page.count < BOOK_PAGE_SIZE) ++page.count;
    std::rotate(page.books.begin() + i, page.books.begin() + page.count - 1, page.books.begin() + page.count);
    page.books[i].folder = folder;
  };
  addFolder(LIBRARY_ROOT);
  auto dir = Storage.open(LIBRARY_ROOT);
  if (!dir || !dir.isDirectory()) return page;
  char name[500];
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (!file.isDirectory() || !file.getName(name, sizeof(name)) || name[0] == '.') continue;
    file.close();
    addFolder(std::string(LIBRARY_ROOT) + "/" + name);
  }
  dir.close();
  if (backwards) std::reverse(page.books.begin(), page.books.begin() + page.count);
  // Only fully scan the chapters of the retained books for their natural first track.
  for (size_t i = 0; i < page.count; ++i) {
    page.books[i].firstTrack = nextTrack(page.books[i].folder + "/");
  }
  page.firstIndex = backwards ? page.total - opposite - page.count : opposite;
  page.hasPrevious = backwards ? overflow : opposite != 0;
  page.hasNext = backwards ? opposite != 0 : overflow;
  return page;
}
}  // namespace Mp3PlaybackStore
#endif
