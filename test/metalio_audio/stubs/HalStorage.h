#pragma once
#include <atomic>
#include <cstdio>
#include <string>
namespace fake { inline std::atomic<int> openFiles{0}; }
class HalFile {
 public:
  FILE* file = nullptr;
  ~HalFile() {
    if (file) {
      fclose(file);
      --fake::openFiles;
    }
  }
  int read(void* buf, size_t count) {
    const size_t n = fread(buf, 1, count, file);
    return ferror(file) ? -1 : static_cast<int>(n);
  }
  bool seek64(uint64_t position) { return fseek(file, static_cast<long>(position), SEEK_SET) == 0; }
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
    file.file = fopen(path.c_str(), "rb");
    if (file.file) ++fake::openFiles;
    return file.file != nullptr;
  }
};
inline FakeStorage Storage;
