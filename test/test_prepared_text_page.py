"""Exercise the Metalio prepared-page metadata transfer and SD fallback with host stubs."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'src/activities/reader/EpubReaderActivity.cpp').read_text()
header = (ROOT / 'src/activities/reader/EpubReaderActivity.h').read_text()
metadata = 'struct PreparedTextMetadata {' + header.split('struct PreparedTextMetadata {', 1)[1].split('};', 1)[0] + '};'
ready = source.split('  // Transfer the already-loaded metadata', 1)[1].split('  LOG_INF(', 1)[0]
ready = ready[ready.index('  preparedTextMetadata.emplace'):]
guard = 'bool EpubReaderActivity::canUsePreparedTextPage' + source.split('bool EpubReaderActivity::canUsePreparedTextPage', 1)[1].split('\nvoid EpubReaderActivity::renderPreparedTextPage', 1)[0]
turn = source.split('  updateBookmarkFlag();\n\n  {', 1)[1].split('    lastRenderCompleteMs = millis();', 1)[0]

harness = r'''
#include <cassert>
#include <cstring>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include "Epub/FootnoteEntry.h"
#include "Epub/PageLink.h"
#include "Epub/ReaderRenderSpec.h"

#define FREEINK_DEVICE_METALIO_EINK4_PLUS 1
#define BOARD_HAS_PSRAM 1
#define LOG_INF(tag, ...) log(__VA_ARGS__)
#define LOG_ERR(tag, ...) log(__VA_ARGS__)
template<typename... T> void log(T...) {}
unsigned long millis() { return 100; }
constexpr int UI_12_FONT_ID = 0, STR_PAGE_LOAD_ERROR = 0;
int tr(int s) { return s; }
struct HalDisplay { enum class GrayscaleBase { Combined, Separate }; };
struct GfxRenderer {
  enum Mode { BW, Gray };
  size_t bytes = 4;
  bool frame = true, absolute = false, gray = false, strip = true;
  Mode mode = BW;
  HalDisplay::GrayscaleBase base = HalDisplay::GrayscaleBase::Combined;
  size_t getBufferSize() const { return bytes; }
  bool hasFrameBuffer() const { return frame; }
  Mode getRenderMode() const { return mode; }
  bool grayPlanesAreAbsolute() const { return absolute; }
  bool isGrayFrame() const { return gray; }
  struct Caps { bool stripUploads; HalDisplay::GrayscaleBase base; };
  Caps grayscaleCapabilities() const { return {strip, base}; }
  void clearScreen() {}
  void drawCenteredText(int, int, int, bool, int) {}
  void displayBuffer() {}
} ;
namespace EpdFontFamily { constexpr int BOLD = 0; }
struct Settings {
  uint8_t orientation = 0, readerInkWeight = 0;
  bool textAntiAliasing = true;
  ReaderRenderSpec spec;
  ReaderRenderSpec readerRenderSpec(int, int) const { return spec; }
} SETTINGS;
struct Display { bool inverted = false; bool isInverted() const { return inverted; } } display;
struct HalMemory {
  struct Heap { size_t freeBytes, largestBlockBytes; };
  static inline Heap heap = {100000, 50000};
  static Heap getInternalHeap() { return heap; }
};
struct Page {
  uint32_t visibleTextOffset = 0;
  std::vector<FootnoteEntry> footnotes;
  std::vector<PageLink> links;
  static inline int alive = 0;
  Page() { ++alive; }
  ~Page() { --alive; }
};
std::unique_ptr<Page> makePage(uint32_t offset) {
  auto p = std::make_unique<Page>();
  p->visibleTextOffset = offset;
  p->footnotes.resize(1);
  std::strcpy(p->footnotes[0].href, "chapter.xhtml#note");
  p->links.resize(1);
  std::strcpy(p->links[0].href, "chapter.xhtml#link");
  p->links[0].x = 13;
  p->links[0].y = 23;
  return p;
}
struct Section {
  int currentPage = 4;
  bool building = false, partial = false, fail = false;
  static inline int loads = 0;
  bool isBuilding() const { return building; }
  bool isPartial() const { return partial; }
  std::unique_ptr<Page> loadPage(int page) { assert(page == currentPage); ++loads; return fail ? nullptr : makePage(555); }
  void abandonBuild() {}
  void clearCache() {}
};
struct EpubReaderActivity {
''' + metadata + r'''
  std::optional<PreparedTextMetadata> preparedTextMetadata;
  bool preparedTextForwardTurn = true;
  std::unique_ptr<uint8_t[]> preparedTextPlanes = std::make_unique<uint8_t[]>(12);
  size_t preparedTextBytes = 4;
  std::unique_ptr<Section> section = std::make_unique<Section>();
  int currentSpineIndex = 2, preparedTextSpine = 2, preparedTextPage = 4;
  int preparedTextTop = 1, preparedTextRight = 2, preparedTextBottom = 3, preparedTextLeft = 4;
  uint8_t preparedTextOrientation = 0, preparedTextInkWeight = 0;
  uint8_t preparedTextParagraphIndent = SETTINGS.spec.paragraphIndentSpaces;
  uint32_t preparedTextLayout = readerRenderSpecSignature(SETTINGS.spec);
  bool automaticPageTurnActive = false, searchHighlight = false, footnoteDepth = false, forcedRefreshPending = false;
  enum class Overlay { None, Menu };
  Overlay overlay = Overlay::None;
  int pagesUntilFullRefresh = 3, buildViewportWidth = 100, buildViewportHeight = 100;
  GfxRenderer renderer;
  std::optional<uint32_t> currentPageVisibleOffset;
  std::vector<FootnoteEntry> currentPageFootnotes;
  std::vector<PageLink> currentPageLinks;
  int currentPageLinkMarginLeft = -1, currentPageLinkMarginTop = -1;
  int pageLoadRetryCount = 1, preparedRenders = 0, normalRenders = 0, updates = 0;
  static constexpr int MAX_PAGE_LOAD_RETRIES = 3;
  static constexpr size_t RENDER_MIN_FREE_HEAP = 24 * 1024, BACKGROUND_BUILD_MIN_MAX_ALLOC = 16 * 1024;
  bool canUsePreparedTextPage(int, int, int, int) const;
  bool prepare(std::unique_ptr<Page> page) {
''' + ready + r'''
    return true;
  }
  void requestUpdate() { ++updates; }
  void showPendingSyncSaveError() {}
  void renderPreparedTextPage() { assert(!preparedTextMetadata); ++preparedRenders; }
  void renderContents(std::unique_ptr<Page> p, int, int, int, int) { assert(p); ++normalRenders; }
  void turnPage() {
    const int orientedMarginTop = 1, orientedMarginRight = 2, orientedMarginBottom = 3, orientedMarginLeft = 4;
    {''' + turn + r'''
    }
  }
};
''' + guard + r'''
int main() {
  const auto check = [](const EpubReaderActivity& r, bool hit) {
    assert(!r.preparedTextMetadata && Page::alive == 0);
    assert(r.currentPageVisibleOffset == (hit ? 123u : 555u));
    assert(r.currentPageFootnotes.size() == 1 && r.currentPageLinks.size() == 1);
    assert(std::strcmp(r.currentPageFootnotes[0].href, "chapter.xhtml#note") == 0);
    assert(std::strcmp(r.currentPageLinks[0].href, "chapter.xhtml#link") == 0);
    assert(r.currentPageLinks[0].x == 13 && r.currentPageLinks[0].y == 23);
    assert(r.currentPageLinkMarginLeft == 4 && r.currentPageLinkMarginTop == 1);
    assert(r.pageLoadRetryCount == 0);
    assert(r.preparedRenders == (hit ? 1 : 0) && r.normalRenders == (hit ? 0 : 1));
  };
  {
    EpubReaderActivity r;
    auto p = makePage(123);
    const auto* originalNotes = p->footnotes.data();
    const auto* originalLinks = p->links.data();
    assert(r.prepare(std::move(p)) && Page::alive == 0);
    assert(r.preparedTextMetadata->footnotes.data() == originalNotes);
    assert(r.preparedTextMetadata->links.data() == originalLinks);
    Section::loads = 0;
    r.turnPage();
    assert(Section::loads == 0);
    assert(r.currentPageFootnotes.data() == originalNotes && r.currentPageLinks.data() == originalLinks);
    check(r, true);
  }
  {
    EpubReaderActivity r;
    auto p = std::make_unique<Page>();
    p->visibleTextOffset = 321;
    assert(r.prepare(std::move(p)) && Page::alive == 0);
    Section::loads = 0;
    r.turnPage();
    assert(Section::loads == 0 && r.preparedRenders == 1 && r.normalRenders == 0);
    assert(r.currentPageVisibleOffset == 321u && r.currentPageFootnotes.empty() && r.currentPageLinks.empty());
  }
  for (int reason = 0; reason < 18; ++reason) {
    SETTINGS = {};
    display.inverted = false;
    EpubReaderActivity r;
    assert(r.prepare(makePage(123)));
    switch (reason) {
      case 0: r.preparedTextMetadata.reset(); break;
      case 1: r.preparedTextForwardTurn = false; break;
      case 2: ++r.currentSpineIndex; break;
      case 3: ++r.section->currentPage; break;
      case 4: ++r.preparedTextTop; break;
      case 5: ++SETTINGS.orientation; break;
      case 6: ++SETTINGS.readerInkWeight; break;
      case 7: ++SETTINGS.spec.paragraphIndentSpaces; break;
      case 8: r.section->building = true; break;
      case 9: r.section->partial = true; break;
      case 10: SETTINGS.textAntiAliasing = false; break;
      case 11: r.searchHighlight = true; break;
      case 12: r.footnoteDepth = true; break;
      case 13: r.pagesUntilFullRefresh = 1; break;
      case 14: r.overlay = EpubReaderActivity::Overlay::Menu; break;
      case 15: r.renderer.frame = false; break;
      case 16: display.inverted = true; break;
      case 17: r.forcedRefreshPending = true; break;
    }
    Section::loads = 0;
    r.turnPage();
    assert(Section::loads == 1);
    check(r, false);
  }
  SETTINGS = {};
  display.inverted = false;
  {
    EpubReaderActivity r;
    HalMemory::heap = {1000, 1000};
    assert(!r.prepare(makePage(123)) && !r.preparedTextMetadata && Page::alive == 0);
    Section::loads = 0;
    r.turnPage();
    assert(Section::loads == 1);
    check(r, false);
  }
  {
    EpubReaderActivity r;
    r.section->fail = true;
    Section::loads = 0;
    r.turnPage();
    assert(Section::loads == 1 && !r.section && r.updates == 1);
    assert(r.preparedRenders == 0 && r.normalRenders == 0);
  }
}
'''

with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / 'prepared.cpp'
    executable = Path(directory) / 'prepared'
    cpp.write_text(harness)
    subprocess.run(['c++', '-std=c++20', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT / 'lib/Epub'),
                    str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print('Prepared page metadata and SD fallback: PASS')
