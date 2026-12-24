#include "EpubTextSearch.h"

#include <Epub/VisibleTextUtils.h>
#include <Epub/htmlEntities.h>
#include <Utf8.h>
#include <XmlParserUtils.h>

#include <algorithm>
#include <cstring>
#include <string_view>

namespace epubSearch {
namespace {
uint32_t normalize(uint32_t cp) {
  if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n' || cp == 0xA0 || cp == 0x202F ||
      (cp >= 0x2000 && cp <= 0x200A)) return ' ';
  return cp;
}

// Hungarian combining accents, with both lowercase and uppercase source letters.
uint32_t composeHungarian(const uint32_t base, const uint32_t mark) {
  struct Pair { uint32_t base, mark, lower, upper; };
  static constexpr Pair pairs[] = {
      {'a', 0x301, 0xE1, 0xC1}, {'e', 0x301, 0xE9, 0xC9}, {'i', 0x301, 0xED, 0xCD},
      {'o', 0x301, 0xF3, 0xD3}, {'u', 0x301, 0xFA, 0xDA}, {'o', 0x308, 0xF6, 0xD6},
      {'u', 0x308, 0xFC, 0xDC}, {'o', 0x30B, 0x151, 0x150}, {'u', 0x30B, 0x171, 0x170}};
  if (mark != 0x301 && mark != 0x308 && mark != 0x30B) return 0;
  for (const auto& pair : pairs) {
    if (mark != pair.mark) continue;
    if (base == pair.base) return pair.lower;
    if (base == pair.base - 32) return pair.upper;
  }
  return 0;
}

bool blockTag(const char* name) {
  for (const char* tag : {"p", "div", "li", "br", "blockquote", "h1", "h2", "h3", "h4", "h5", "h6",
                          "td", "th", "tr", "section", "article", "hr", "pre", "figure"}) {
    if (VisibleTextUtils::equalsTag(name, tag)) return true;
  }
  return false;
}
// Recognize explicit inline display:none without constructing a stylesheet.
std::string_view trimCss(std::string_view value) {
  constexpr std::string_view whitespace = " \t\r\n\f";
  const auto first = value.find_first_not_of(whitespace);
  if (first == std::string_view::npos) return {};
  return value.substr(first, value.find_last_not_of(whitespace) - first + 1);
}

bool inlineDisplayNone(std::string_view style) {
  bool hidden = false;
  bool important = false;
  while (!style.empty()) {
    const auto end = style.find(';');
    const auto declaration = style.substr(0, end);
    if (end == std::string_view::npos) style = {};
    else style.remove_prefix(end + 1);
    const auto colon = declaration.find(':');
    if (colon == std::string_view::npos ||
        !VisibleTextUtils::equalsTag(trimCss(declaration.substr(0, colon)), "display")) continue;
    auto value = trimCss(declaration.substr(colon + 1));
    const auto bang = value.find('!');
    const bool priority = bang != std::string_view::npos &&
                          VisibleTextUtils::equalsTag(trimCss(value.substr(bang + 1)), "important");
    if (important && !priority) continue;
    if (priority) value = trimCss(value.substr(0, bang));
    hidden = VisibleTextUtils::equalsTag(value, "none");
    important = priority;
  }
  return hidden;
}

bool suppressedElement(const XML_Char** attrs) {
  if (!attrs) return false;
  for (size_t i = 0; attrs[i]; i += 2) {
    const std::string_view name = attrs[i];
    const std::string_view value = attrs[i + 1];
    if (name == "hidden" || (name == "role" && value == "doc-pagebreak") ||
        (name == "epub:type" && value == "pagebreak") || (name == "style" && inlineDisplayNone(value))) return true;
  }
  return false;
}
}  // namespace

void Hit::append(const uint32_t cp) {
  char bytes[4];
  const size_t count = utf8AppendCodepoint(bytes, cp) - bytes;
  if (length + count >= preview.size()) return;
  std::memcpy(preview.data() + length, bytes, count);
  length += count;
  preview[length] = '\0';
}

void Batch::reset(const Direction nextDirection, const Position nextAnchor) {
  direction = nextDirection;
  anchor = nextAnchor;
  count = 0;
  extra = false;
}

void Batch::add(const Hit& hit) {
  if (direction == Direction::Forward) {
    if (!(anchor < hit.start)) return;
    if (count == hits.size()) {
      extra = true;
      return;
    }
  } else {
    if (!(hit.start < anchor)) return;
    if (count == hits.size()) {
      std::move(hits.begin() + 1, hits.end(), hits.begin());
      --count;
      extra = true;
    }
  }
  hits[count++] = hit;
}

void Batch::extend(const int spine, const uint32_t offset, const uint32_t cp) {
  for (size_t i = count; i > 0; --i) {
    Hit& hit = hits[i - 1];
    if (hit.start.spine != spine || hit.suffix >= CONTEXT) break;
    if (offset >= hit.end) {
      hit.append(cp);
      ++hit.suffix;
    }
  }
}

bool Batch::hasPrevious() const {
  return direction == Direction::Previous ? extra : anchor.spine >= 0;
}

bool Batch::hasNext() const {
  return direction == Direction::Forward ? extra : true;
}

Scanner::~Scanner() { reset(); }

bool Scanner::setQuery(const char* input) {
  querySize = 0;
  const auto* cursor = reinterpret_cast<const unsigned char*>(input);
  while (*cursor) {
    const uint32_t cp = normalize(utf8NextCodepoint(&cursor));
    if (cp == 0xAD) continue;
    if (querySize) {
      const auto combined = composeHungarian(query[querySize - 1], cp);
      if (combined) {
        query[querySize - 1] = utf8SmallCapsUpper(combined);
        continue;
      }
    }
    if (cp == ' ' && (!querySize || query[querySize - 1] == ' ')) continue;
    if (querySize == query.size()) return false;
    query[querySize++] = utf8SmallCapsUpper(cp);
  }
  if (querySize && query[querySize - 1] == ' ') --querySize;
  return querySize != 0;
}

bool Scanner::begin(const int chapter) {
  reset();
  if (!querySize) return false;
  spine = chapter;
  parser = XML_ParserCreate(nullptr);
  if (!parser) return false;
  XML_SetUserData(parser, this);
  XML_SetElementHandler(parser, startElement, endElement);
  XML_SetCharacterDataHandler(parser, characterData);
  XML_SetDefaultHandlerExpand(parser, entity);
  return true;
}

bool Scanner::feed(const char* bytes, const size_t count) {
  if (!parser || error) return false;
  if (htmlEnded) return true;
  if (XML_Parse(parser, bytes, static_cast<int>(count), XML_FALSE) == XML_STATUS_ERROR && !htmlEnded) error = true;
  return !error;
}

bool Scanner::finish() {
  const bool ok = parser && !error &&
                  (htmlEnded || XML_Parse(parser, nullptr, 0, XML_TRUE) == XML_STATUS_OK);
  if (ok) flushPending();
  reset();
  return ok;
}

void Scanner::reset() {
  destroyXmlParser(parser);
  insideBody = false;
  error = false;
  htmlEnded = false;
  hiddenDepth = 0;
  suppressedDepth = 0;
  visibleOffset = 0;
  pending = false;
  historyCount = 0;
  writeIndex = 0;
}

void Scanner::flushPending() {
  if (!pending) return;
  character(pendingValue, pendingStart, pendingEnd);
  pending = false;
}

void Scanner::breakText() {
  flushPending();
  if (historyCount && recent(0).value != ' ') batch.extend(spine, visibleOffset, ' ');
  historyCount = 0;
  writeIndex = 0;
}

const Scanner::Glyph& Scanner::recent(const size_t back) const {
  return history[(writeIndex + history.size() - 1 - back) % history.size()];
}

void Scanner::character(const uint32_t cp, const uint32_t offset, const uint32_t end) {
  const uint32_t value = normalize(cp);
  if (value == 0xAD) return;
  if (value == ' ' && (!historyCount || recent(0).value == ' ')) return;
  batch.extend(spine, offset, value);
  history[writeIndex] = {value, offset};
  writeIndex = (writeIndex + 1) % history.size();
  historyCount = std::min(historyCount + 1, history.size());
  if (historyCount < querySize || utf8SmallCapsUpper(value) != query[querySize - 1]) return;
  for (size_t i = 0; i < querySize; ++i) {
    if (utf8SmallCapsUpper(recent(i).value) != query[querySize - 1 - i]) return;
  }
  scratch.start = {spine, recent(querySize - 1).offset};
  scratch.end = end;
  scratch.length = 0;
  scratch.suffix = 0;
  scratch.preview[0] = '\0';
  for (size_t i = std::min(historyCount, querySize + CONTEXT); i > 0; --i) scratch.append(recent(i - 1).value);
  batch.add(scratch);
}

void Scanner::text(const char* bytes, const int count) {
  if (!insideBody || hiddenDepth || batch.fullForward()) return;
  const auto* cursor = reinterpret_cast<const unsigned char*>(bytes);
  const auto* end = cursor + count;
  while (cursor < end) {
    const uint32_t cp = utf8NextCodepoint(&cursor);
    const uint32_t offset = visibleOffset++;
    if (suppressedDepth) continue;
    if (pending) {
      const uint32_t combined = composeHungarian(pendingValue, cp);
      if (combined) {
        pendingValue = combined;
        pendingEnd = offset + 1;
        continue;
      }
      flushPending();
    }
    pendingValue = cp;
    pendingStart = offset;
    pendingEnd = offset + 1;
    pending = true;
  }
}

void XMLCALL Scanner::startElement(void* user, const XML_Char* name, const XML_Char** attrs) {
  auto& self = *static_cast<Scanner*>(user);
  if (VisibleTextUtils::equalsTag(name, "body")) self.insideBody = true;
  if (self.insideBody && (self.hiddenDepth || VisibleTextUtils::isNonVisibleElement(name))) ++self.hiddenDepth;
  if (self.insideBody && (self.suppressedDepth || suppressedElement(attrs))) ++self.suppressedDepth;
  if (!self.hiddenDepth && !self.suppressedDepth && blockTag(name)) self.breakText();
}

void XMLCALL Scanner::endElement(void* user, const XML_Char* name) {
  auto& self = *static_cast<Scanner*>(user);
  const bool skip = self.hiddenDepth || self.suppressedDepth;
  if (self.hiddenDepth) --self.hiddenDepth;
  if (self.suppressedDepth) --self.suppressedDepth;
  if (!skip && blockTag(name)) self.breakText();
  if (VisibleTextUtils::equalsTag(name, "body")) {
    self.flushPending();
    self.insideBody = false;
  }
  if (VisibleTextUtils::equalsTag(name, "html")) self.htmlEnded = true;
}

void XMLCALL Scanner::characterData(void* user, const XML_Char* bytes, const int count) {
  static_cast<Scanner*>(user)->text(bytes, count);
}

void XMLCALL Scanner::entity(void* user, const XML_Char* bytes, const int count) {
  if (count < 3 || bytes[0] != '&' || bytes[count - 1] != ';') return;
  const char* resolved = lookupHtmlEntity(bytes, count);
  if (resolved) static_cast<Scanner*>(user)->text(resolved, std::strlen(resolved));
  else static_cast<Scanner*>(user)->text(bytes, count);
}
}  // namespace epubSearch
