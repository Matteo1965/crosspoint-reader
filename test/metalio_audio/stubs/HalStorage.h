#pragma once
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
namespace fake {
inline std::atomic<int> openFiles{0};
inline std::string sdRoot;
inline bool failReplace = false;
inline std::filesystem::path physical(const std::string& path) { return sdRoot + path; }
}
class HalFile {
 public:
  FILE* file = nullptr;
  std::filesystem::path path;
  std::filesystem::directory_iterator dir;
  bool directory = false;
  HalFile() = default;
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;
  HalFile(HalFile&& other) noexcept
      : file(std::exchange(other.file, nullptr)), path(std::move(other.path)), dir(std::move(other.dir)),
        directory(std::exchange(other.directory, false)) {}
  HalFile& operator=(HalFile&& other) noexcept {
    if (this != &other) {
      close();
      file = std::exchange(other.file, nullptr);
      path = std::move(other.path);
      dir = std::move(other.dir);
      directory = std::exchange(other.directory, false);
    }
    return *this;
  }
  ~HalFile() { close(); }
  bool close() {
    directory = false;
    dir = {};
    if (!file) return true;
    const bool ok = fclose(file) == 0;
    file = nullptr;
    --fake::openFiles;
    return ok;
  }
  explicit operator bool() const { return file || directory; }
  bool isDirectory() const { return directory; }
  size_t getName(char* name, size_t count) {
    const auto value = path.filename().string();
    if (value.size() >= count) return 0;
    std::memcpy(name, value.c_str(), value.size() + 1);
    return value.size();
  }
  HalFile openNextFile() {
    HalFile out;
    if (dir == std::filesystem::directory_iterator{}) return out;
    out.path = dir->path();
    out.directory = dir->is_directory();
    if (!out.directory) {
      out.file = fopen(out.path.c_str(), "rb");
      if (out.file) ++fake::openFiles;
    }
    ++dir;
    return out;
  }
  int read(void* buf, size_t count) {
    const size_t n = fread(buf, 1, count, file);
    return ferror(file) ? -1 : static_cast<int>(n);
  }
  size_t write(const void* buf, size_t count) { return fwrite(buf, 1, count, file); }
  bool seek64(uint64_t position) { return fseek(file, static_cast<long>(position), SEEK_SET) == 0; }
  uint32_t modificationTime() {
    return static_cast<uint32_t>(std::filesystem::last_write_time(path).time_since_epoch().count());
  }
  uint64_t fileSize64() {
    const long p = ftell(file);
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, p, SEEK_SET);
    return size;
  }
};
struct FakeStorage {
  bool openFileForRead(const char*, const std::string& path, HalFile& file) {
    file.path = fake::physical(path);
    file.file = fopen(file.path.c_str(), "rb");
    if (file.file) ++fake::openFiles;
    return file.file != nullptr;
  }
  bool openFileForWrite(const char*, const std::string& path, HalFile& file) {
    file.path = fake::physical(path);
    file.file = fopen(file.path.c_str(), "wb");
    if (file.file) ++fake::openFiles;
    return file.file != nullptr;
  }
  HalFile open(const char* path) {
    HalFile out;
    out.path = fake::physical(path);
    out.directory = std::filesystem::is_directory(out.path);
    if (out.directory) out.dir = std::filesystem::directory_iterator(out.path);
    return out;
  }
  bool ensureDirectoryExists(const char* path) {
    std::error_code ec;
    std::filesystem::create_directories(fake::physical(path), ec);
    return !ec;
  }
  bool exists(const char* path) { return std::filesystem::exists(fake::physical(path)); }
  bool remove(const char* path) { return std::filesystem::remove(fake::physical(path)); }
  bool replaceFile(const char* from, const char* to) {
    if (fake::failReplace) return false;
    std::error_code ec;
    std::filesystem::rename(fake::physical(from), fake::physical(to), ec);
    return !ec;
  }
};
inline FakeStorage Storage;
