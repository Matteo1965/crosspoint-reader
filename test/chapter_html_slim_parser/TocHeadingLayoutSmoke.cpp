#include <Epub/Page.h>
#include <Epub/parsers/ChapterHtmlSlimParser.h>
#include <GfxRenderer.h>

#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

struct Line {
  int y;
  int font;
  bool heading;
  std::string text;
};

static std::vector<Line> layout(const std::string& path, bool embedded, bool partial, bool recognize, uint8_t before,
                                uint8_t after, uint8_t size) {
  constexpr int BASE = 10;
  GfxRenderer renderer;
  renderer.fontMap.emplace(BASE, EpdFontFamily(12, nullptr));
  renderer.setFontVariantProvider({&renderer, [](void* ctx, int id, float scale) {
    auto& r = *static_cast<GfxRenderer*>(ctx);
    int variant = id * 1000 + static_cast<int>(scale * 100 + 0.5f);
    r.fontMap.emplace(variant, EpdFontFamily(12, nullptr));
    return variant;
  }});
  std::vector<Line> lines;
  ChapterHtmlSlimParser parser(nullptr, path, renderer, BASE, 1.0f, 0, 0, 480, 800, false, false,
      [&](std::unique_ptr<Page> page, auto, auto, auto) {
        for (const auto& element : page->elements) {
          if (element->getTag() != TAG_PageLine) continue;
          const auto* block = static_cast<const PageLine&>(*element).getBlock();
          const auto& style = block->getBlockStyle();
          lines.push_back({element->yPos, block->blockFontId(BASE), style.keepWithNext, block->wordText(0)});
        }
      }, embedded, "", "", 0, {"title"});
  parser.setSelectiveStyle(partial);
  parser.setHeadingSpacingBeforePercent(before);
  parser.setHeadingSpacingPercent(after);
  parser.setHeadingSizePercent(size);
  if (recognize) {
    auto probe = std::make_unique<TocHeadingProbe>();
    probe->add("Title", 0);
    parser.setTocHeadingProbe(std::move(probe));
  }
  assert(parser.parseAndBuildPages());
  return lines;
}

int main(int argc, char** argv) {
  assert(argc == 2);
  const std::string path = argv[1];
  {
    std::ofstream file(path);
    file << "<html><body><p id='title'><b>Title</b></p><p><b>Title</b></p><p>Body</p></body></html>";
  }
  for (const bool partial : {false, true}) {
    const auto lines = layout(path, false, partial, true, 100, 200, 150);
    assert(lines.size() == 3);
    assert(lines[0].text == "Title" && lines[0].heading && lines[0].font == 10150 && lines[0].y == 16);
    assert(!lines[1].heading && lines[1].font == 10 && lines[1].y == 64);
    assert(!lines[2].heading && lines[2].font == 10 && lines[2].y == 80);
  }
  const auto full = layout(path, true, false, true, 100, 200, 150);
  assert(full.size() == 3);
  assert(full[0].heading && full[0].font == 10150 && full[0].y == 0);
  assert(full[1].y == 16 && !full[1].heading);
  const auto off = layout(path, false, false, false, 100, 200, 150);
  assert(off.size() == 3);
  assert(!off[0].heading && off[0].font == 10 && off[0].y == 0);
  const auto zero = layout(path, false, false, true, 0, 0, 0);
  assert(zero.size() == 3 && zero[0].heading && zero[0].y == 0 && zero[1].y == 16);
  std::puts("TOC heading layout: PASS");
}
