#pragma once

#include <expat.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Epub/htmlEntities.h"

// Match a TOC label to a paragraph at its own target. A centered or bold
// paragraph alone is not evidence that it is a chapter title.
class TocHeadingProbe {
 public:
  static constexpr size_t MAX_TARGETS = 96;
  static constexpr size_t MAX_TITLE_BYTES = 256;
  static constexpr size_t MAX_LABEL_STORAGE = 4096;

  struct Matches {
    std::array<XML_Index, MAX_TARGETS> offsets{};
    size_t count = 0;
    bool contains(XML_Index offset) const {
      return std::binary_search(offsets.begin(), offsets.begin() + count, offset);
    }
  };

  // anchorIndex == -1 denotes a TOC entry linking to the spine start.
  void add(std::string title, int anchorIndex) {
    if (count == MAX_TARGETS || title.empty() || title.size() > MAX_TITLE_BYTES ||
        title.capacity() > MAX_LABEL_STORAGE - labelBytes) return;
    title.resize(normalize(title.data(), title.size()));
    if (title.empty()) return;
    labelBytes += title.capacity();
    targets[count++] = {std::move(title), anchorIndex};
  }

  bool empty() const { return count == 0; }
  bool done() const { return remaining == 0 && captureDepth == 0; }
  const Matches& result() const { return matches; }

  void attach(XML_Parser parser, const std::vector<std::string>& anchors) {
    this->parser = parser;
    this->anchors = &anchors;
    remaining = count;
    XML_SetUserData(parser, this);
    XML_SetElementHandler(parser, start, end);
    XML_SetCharacterDataHandler(parser, text);
    XML_SetDefaultHandlerExpand(parser, entity);
  }

 private:
  struct Target {
    std::string title;
    int anchorIndex = -1;
    bool resolved = false;
    bool candidate = false;
  };
  std::array<Target, MAX_TARGETS> targets{};
  size_t count = 0;
  size_t remaining = 0;
  size_t labelBytes = 0;
  const std::vector<std::string>* anchors = nullptr;
  XML_Parser parser = nullptr;
  Matches matches;
  int depth = 0;
  int bodyDepth = 0;
  int captureDepth = 0;
  int ignoredDepth = 0;
  bool firstParagraph = true;
  bool valid = false;
  XML_Index captureOffset = -1;
  char buffer[MAX_TITLE_BYTES * 2]{};
  size_t used = 0;

  // Normalize XML whitespace and UTF-8 NBSP in-place; preserve other bytes
  // (including accents and case) and never match a truncated label.
  static size_t normalize(char* value, size_t size) {
    size_t out = 0;
    bool gap = false;
    for (size_t i = 0; i < size; ++i) {
      const unsigned char c = value[i];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
          (c == 0xc2 && i + 1 < size && static_cast<unsigned char>(value[i + 1]) == 0xa0)) {
        if (c == 0xc2) ++i;
        gap = out != 0;
        continue;
      }
      if (gap) value[out++] = ' ';
      gap = false;
      value[out++] = value[i];
    }
    return out;
  }

  static const char* attr(const XML_Char** attrs, const char* key) {
    for (size_t i = 0; attrs && attrs[i]; i += 2) {
      if (strcmp(attrs[i], key) == 0) return attrs[i + 1];
    }
    return nullptr;
  }

  static bool inlineTextTag(const char* name) {
    constexpr const char* TAGS[] = {"span", "b", "strong", "i", "em", "u", "a", "small", "sup", "sub", "s", "br"};
    for (const char* tag : TAGS) {
      if (strcmp(name, tag) == 0) return true;
    }
    return false;
  }

  void append(const char* data, size_t length) {
    if (!valid) return;
    if (length > sizeof(buffer) - used) {
      valid = false;
      return;
    }
    memcpy(buffer + used, data, length);
    used += length;
  }

  static void XMLCALL start(void* ctx, const XML_Char* name, const XML_Char** attrs) {
    auto& self = *static_cast<TocHeadingProbe*>(ctx);
    ++self.depth;
    if (strcmp(name, "body") == 0) self.bodyDepth = self.depth;
    if (!self.bodyDepth || self.ignoredDepth) return;
    if (attr(attrs, "hidden") || strcmp(name, "nav") == 0 || strcmp(name, "aside") == 0 ||
        strcmp(name, "table") == 0 || strcmp(name, "figure") == 0 ||
        strcmp(name, "script") == 0 || strcmp(name, "style") == 0) {
      if (self.captureDepth) self.valid = false;
      self.ignoredDepth = self.depth;
      return;
    }
    if (self.captureDepth) {
      if (!inlineTextTag(name)) self.valid = false;
      if (strcmp(name, "br") == 0) self.append(" ", 1);
      return;
    }

    const bool paragraph = strcmp(name, "p") == 0;
    const bool semanticHeading = name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && name[2] == '\0';
    const bool atSpineStart = (paragraph || semanticHeading) && self.firstParagraph;
    if (paragraph || semanticHeading) self.firstParagraph = false;
    const char* id = attr(attrs, "id");
    for (size_t i = 0; i < self.count; ++i) {
      auto& target = self.targets[i];
      if (target.resolved) continue;
      const bool atTarget = target.anchorIndex < 0
                                ? atSpineStart
                                : id && static_cast<size_t>(target.anchorIndex) < self.anchors->size() &&
                                      (*self.anchors)[target.anchorIndex] == id;
      if (!atTarget) continue;
      target.resolved = true;
      --self.remaining;
      if (!paragraph) continue;
      target.candidate = true;
      self.captureDepth = self.depth;
      self.captureOffset = XML_GetCurrentByteIndex(self.parser);
      self.used = 0;
      self.valid = true;
    }
  }

  static void XMLCALL text(void* ctx, const XML_Char* value, int length) {
    auto& self = *static_cast<TocHeadingProbe*>(ctx);
    if (self.captureDepth && !self.ignoredDepth) self.append(value, static_cast<size_t>(length));
  }

  static void XMLCALL entity(void* ctx, const XML_Char* value, int length) {
    if (length < 3 || value[0] != '&' || value[length - 1] != ';') return;
    const char* expanded = lookupHtmlEntity(value, static_cast<size_t>(length));
    if (expanded) {
      text(ctx, expanded, static_cast<int>(strlen(expanded)));
    } else {
      text(ctx, value, length);
    }
  }

  static void XMLCALL end(void* ctx, const XML_Char*) {
    auto& self = *static_cast<TocHeadingProbe*>(ctx);
    if (self.captureDepth == self.depth) {
      const std::string_view title(self.buffer, normalize(self.buffer, self.used));
      bool matched = false;
      for (size_t i = 0; i < self.count; ++i) {
        auto& target = self.targets[i];
        if (!target.candidate) continue;
        matched |= self.valid && title == target.title;
        target.candidate = false;
      }
      if (matched && self.captureOffset >= 0) self.matches.offsets[self.matches.count++] = self.captureOffset;
      self.captureDepth = 0;
    }
    if (self.ignoredDepth == self.depth) self.ignoredDepth = 0;
    if (self.bodyDepth == self.depth) self.bodyDepth = 0;
    --self.depth;
  }
};
