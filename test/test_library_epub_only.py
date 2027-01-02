"""Host regression of library format-filter row mapping and cover-grid inputs."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
activity = (ROOT / "src/activities/library/LibraryListActivity.cpp").read_text()
home = (ROOT / "src/activities/home/HomeActivity.cpp").read_text()
fs = (ROOT / "lib/FsHelpers/FsHelpers.cpp").read_text()


def method(source, signature):
    return signature + source.split(signature, 1)[1].split("\n}", 1)[0] + "\n}\n"


# Use the actual extension test and activity methods, with an in-memory SD index
# and recent-book store. The real firmware/FreeInkUI is not needed for this test.
code = r'''
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
#define LOG_ERR(...) ((void)0)
struct { uint8_t libraryEpubOnly=0, libraryRecentOpenedOnly=0, libraryUseMetadata=1; } SETTINGS;
bool failAlloc = false;
template<class T> auto makeUniqueNoThrow(size_t n) {
  return failAlloc ? std::unique_ptr<T>{} : std::make_unique<T>(n);
}
template<class T> auto makeUniqueNoThrow() { return std::make_unique<T>(); }
namespace FsHelpers {
''' + method(fs, "bool checkFileExtension(") + '''
bool hasEpubExtension(std::string_view s) { return checkFileExtension(s, ".epub"); }
}
struct RecentBook { std::string path, title, author; };
struct RecentBooksStore {
  static constexpr int MAX_RECENT_BOOKS = 10;
  std::vector<RecentBook> books;
  const auto& getBooks() const { return books; }
  static bool isMissing(const RecentBook&) { return false; }
} RECENT_BOOKS;
struct HalFile { size_t fileSize() { return 0; } };
struct { bool openFileForRead(const char*, const char*, HalFile&) { return false; } } Storage;
namespace library {
enum class SortOrder { RecentAsc, RecentDesc, TitleAsc, TitleDesc, AuthorAsc, AuthorDesc };
struct ClixRecord { uint16_t slot; char fold[96]; uint8_t foldLen; };
struct BookIdentity { uint64_t pathHash; uint32_t fileSize; };
uint64_t clixPathHash(const char* p, size_t n) { return std::hash<std::string_view>{}(std::string_view(p,n)); }
std::string fold(std::string_view s) {
  std::string out(s);
  for (auto& c:out) c=std::tolower(static_cast<unsigned char>(c));
  return out;
}
bool matchesQuery(std::string_view s, std::string_view needle) { return s.find(needle)!=s.npos; }
std::vector<RecentBook> data = {
  {"a.txt","alpha","alice"}, {"b.epub","beta","alice"},
  {"c.EPUB","gamma","bob"}, {"d.md","delta","bob"},
  {"e.epub","epsilon","alice"}, {"f.epub.bak","other","alice"},
};
struct BuildStats {};
const char* libraryIndexPath() { return ""; }
bool buildLibraryIndex(const char*, BuildStats&, bool) { return true; }
struct LibraryIndexFile {
  bool isOpen() const { return true; }
  bool open(const char*) { return true; }
  void close() {}
  static inline int nameReads = 0;
  bool ioFailed() const { return false; }
  uint16_t bookCount() const { return data.size(); }
  uint16_t ordinalForRow(SortOrder order, uint16_t row) const {
    if (row>=data.size()) return 0xffff;
    bool reverse = order==SortOrder::RecentDesc || order==SortOrder::TitleDesc || order==SortOrder::AuthorDesc;
    return reverse ? data.size()-1-row : row;
  }
  bool readRecord(uint16_t slot, ClixRecord& r) {
    if (slot>=data.size()) return false;
    r.slot=slot;
    auto s=fold(data[slot].title);
    r.foldLen=s.size(); std::memcpy(r.fold,s.data(),s.size()); return true;
  }
  bool readName(const ClixRecord& r, std::string& s) { ++nameReads; s=data[r.slot].path; return true; }
  bool readPath(const ClixRecord& r, std::string& s) { return readName(r,s); }
  bool readTitle(const ClixRecord& r, std::string& s) { s=data[r.slot].title; return true; }
  bool readAuthor(const ClixRecord& r, std::string& s) { s=data[r.slot].author; return true; }
  bool recentRowsFor(BookIdentity* ids,int count,uint16_t* rows) {
    for(int i=0;i<count;++i) {
      rows[i]=0xffff;
      for(size_t j=0;j<data.size();++j)
        if(ids[i].pathHash==clixPathHash(data[j].path.data(),data[j].path.size())) rows[i]=j;
    }
    return true;
  }
};
}
using library::SortOrder;
constexpr int RECENT_TAB=0;
constexpr bool isDescending(SortOrder order) {
  return order==SortOrder::RecentDesc || order==SortOrder::TitleDesc || order==SortOrder::AuthorDesc;
}
struct LibraryListActivity {
  library::LibraryIndexFile index;
  int activeTabIndex=0;
  SortOrder sortOrder=SortOrder::RecentDesc;
  std::string query, headerSearchTitle;
  std::unique_ptr<uint8_t[]> epubMembership;
  std::unique_ptr<uint16_t[]> filtered;
  uint16_t filteredCount=0, groupCount=0;
  bool filterFailed=false, groupsCollapsed=false;
  uint8_t pinnedStoreIndices[10]{};
  uint16_t pinnedAscRows[10]{}, overlapRows[10]{};
  uint8_t pinnedTotal=0, overlapCount=0;
  int pinnedCount() const;
  bool openedOnly() const;
  const RecentBook* storeBook(int) const;
  void resolvePinned();
  void refreshOverlap();
  int bookRowCount() const;
  int rowFor(int) const;
  bool filterActive() const;
  bool prepareEpubMembership();
  void applyFilter();
  void refresh() { resolvePinned(); applyFilter(); }
  std::vector<std::string> paths() {
    std::vector<std::string> out;
    for(int i=0;i<bookRowCount();++i) {
      if(i<pinnedCount()) out.push_back(storeBook(i)->path);
      else out.push_back(library::data.at(index.ordinalForRow(sortOrder,rowFor(i))).path);
    }
    return out;
  }
};
'''
for sig in (
    "int LibraryListActivity::pinnedCount(",
    "bool LibraryListActivity::openedOnly(",
    "const RecentBook* LibraryListActivity::storeBook(",
    "void LibraryListActivity::resolvePinned(",
    "void LibraryListActivity::refreshOverlap(",
    "int LibraryListActivity::bookRowCount(",
    "int LibraryListActivity::rowFor(",
    "bool LibraryListActivity::prepareEpubMembership(",
    "void LibraryListActivity::applyFilter(",
):
    code += method(activity, sig)
code += next(line for line in activity.splitlines() if line.startswith("bool LibraryListActivity::filterActive")) + "\n"
code += r'''
struct CoverGridHomeUi { static constexpr size_t MAX_BOOKS=7; };
struct { void drawPopup(int, const char*) {} } GUI;
#define tr(x) ""
struct HomeActivity {
  int renderer=0;
  bool coverGridUi=true;
  std::vector<RecentBook> recentBooks;
  void loadRecentBooks(int);
  void fillCoverGridFromLibrary();
};
'''
code += method(home, "void HomeActivity::loadRecentBooks(")
code += method(home, "void HomeActivity::fillCoverGridFromLibrary(")
code += r'''
int main() {
  RECENT_BOOKS.books = {library::data[0],library::data[2],
                       {"outside.epub","outside",""},library::data[3],library::data[1]};
  LibraryListActivity a;
  using V=std::vector<std::string>;
  auto check=[&](V expected){assert(a.paths()==expected);};
  a.refresh(); check({"a.txt","c.EPUB","outside.epub","d.md","b.epub","f.epub.bak","e.epub"});
  assert(!a.filtered);
  SETTINGS.libraryEpubOnly=1;
  a.refresh(); check({"c.EPUB","outside.epub","b.epub","e.epub"});
  const int nameReads=library::LibraryIndexFile::nameReads;
  assert(nameReads==static_cast<int>(library::data.size()));
  a.sortOrder=SortOrder::RecentAsc; a.refresh(); check({"b.epub","c.EPUB","e.epub"});
  SETTINGS.libraryRecentOpenedOnly=1; a.refresh(); check({"b.epub","outside.epub","c.EPUB"});
  assert(!a.filtered);
  a.sortOrder=SortOrder::RecentDesc; a.refresh(); check({"c.EPUB","outside.epub","b.epub"});
  a.query="alice"; a.refresh(); check({"e.epub","b.epub"});
  a.activeTabIndex=1; a.sortOrder=SortOrder::TitleAsc; a.refresh(); check({"b.epub","e.epub"});
  a.query.clear(); a.refresh(); check({"b.epub","c.EPUB","e.epub"});
  a.activeTabIndex=2; a.sortOrder=SortOrder::AuthorDesc; a.refresh(); check({"e.epub","c.EPUB","b.epub"});
  assert(library::LibraryIndexFile::nameReads==nameReads);
  failAlloc=true; a.refresh(); assert(a.filterFailed); check({});
  failAlloc=false;
  a.epubMembership.reset();
  a.refresh(); assert(library::LibraryIndexFile::nameReads==2*nameReads);
  SETTINGS.libraryRecentOpenedOnly=0; SETTINGS.libraryEpubOnly=0;
  a.refresh(); check({"f.epub.bak","e.epub","d.md","c.EPUB","b.epub","a.txt"});
  SETTINGS.libraryEpubOnly=1;
  a.activeTabIndex=0; a.sortOrder=SortOrder::RecentDesc;
  RECENT_BOOKS.books.erase(RECENT_BOOKS.books.begin()+1);
  a.refresh(); check({"outside.epub","b.epub","e.epub","c.EPUB"});
  HomeActivity h;
  h.loadRecentBooks(7); h.fillCoverGridFromLibrary();
  V grid;
  for(auto& b:h.recentBooks) grid.push_back(b.path);
  assert(grid==V({"outside.epub","b.epub","e.epub","c.EPUB"}));
  SETTINGS.libraryEpubOnly=0; h.loadRecentBooks(7); h.fillCoverGridFromLibrary();
  assert(h.recentBooks.size()==7); assert(h.recentBooks.front().path=="a.txt");
  SETTINGS.libraryEpubOnly=1; h.coverGridUi=false; h.loadRecentBooks(7);
  assert(h.recentBooks.front().path=="a.txt");
  library::data.clear(); RECENT_BOOKS.books={{"only.txt","",""}};
  a.refresh(); check({}); h.coverGridUi=true; h.loadRecentBooks(7); h.fillCoverGridFromLibrary();
  assert(h.recentBooks.empty());
}
'''
with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / "library.cpp"
    binary = Path(tmp) / "library"
    source.write_text(code)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("Library EPUB-only regression passed")
