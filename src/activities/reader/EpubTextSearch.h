#pragma once

#include <expat.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace epubSearch {
constexpr size_t MAX_QUERY = 96;
constexpr size_t CONTEXT = 24;
constexpr size_t BATCH_SIZE = 12;

struct Position {
  int spine = -1;
  uint32_t offset = 0;
  bool operator<(const Position& other) const {
    return spine < other.spine || (spine == other.spine && offset < other.offset);
  }
};

struct Hit {
  Position start;
  uint32_t end = 0;
  std::array<char, 4 * (MAX_QUERY + 2 * CONTEXT) + 1> preview{};
  uint16_t length = 0;
  uint8_t suffix = 0;
  void append(uint32_t cp);
};

enum class Direction { Forward, Previous };
class Batch {
 public:
  void reset(Direction direction, Position anchor);
  void add(const Hit& hit);
  void extend(int spine, uint32_t offset, uint32_t cp);
  size_t size() const { return count; }
  const Hit& at(size_t index) const { return hits[index]; }
  bool hasPrevious() const;
  bool hasNext() const;
  bool fullForward() const { return direction == Direction::Forward && extra; }

 private:
  std::array<Hit, BATCH_SIZE> hits{};
  size_t count = 0;
  Direction direction = Direction::Forward;
  Position anchor;
  bool extra = false;
};

// One streaming parser and rolling Unicode history, independent of pagination.
class Scanner {
 public:
  explicit Scanner(Batch& batch) : batch(batch) {}
  ~Scanner();
  Scanner(const Scanner&) = delete;
  Scanner& operator=(const Scanner&) = delete;

  bool setQuery(const char* query);
  bool begin(int spine);
  bool feed(const char* bytes, size_t count);
  bool finish();
  void reset();
  bool failed() const { return error; }

 private:
  struct Glyph {
    uint32_t value = 0;
    uint32_t offset = 0;
  };
  Batch& batch;
  XML_Parser parser = nullptr;
  std::array<uint32_t, MAX_QUERY> query{};
  std::array<Glyph, MAX_QUERY + CONTEXT> history{};
  Hit scratch;
  size_t querySize = 0;
  size_t historyCount = 0;
  size_t writeIndex = 0;
  uint32_t visibleOffset = 0;
  uint32_t pendingValue = 0;
  uint32_t pendingStart = 0;
  uint32_t pendingEnd = 0;
  bool pending = false;
  uint32_t hiddenDepth = 0;
  uint32_t suppressedDepth = 0;
  int spine = -1;
  bool insideBody = false;
  bool error = false;
  bool htmlEnded = false;

  void text(const char* bytes, int count);
  void character(uint32_t cp, uint32_t offset, uint32_t end);
  void flushPending();
  void breakText();
  const Glyph& recent(size_t back) const;
  static void XMLCALL startElement(void* user, const XML_Char* name, const XML_Char** attrs);
  static void XMLCALL endElement(void* user, const XML_Char* name);
  static void XMLCALL characterData(void* user, const XML_Char* bytes, int count);
  static void XMLCALL entity(void* user, const XML_Char* bytes, int count);
};
}  // namespace epubSearch
