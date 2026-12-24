#include "EpubTextSearch.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace epubSearch;

void parse(Scanner& scan, int spine, const std::string& xml, size_t chunk = 3) {
  assert(scan.begin(spine));
  for (size_t i = 0; i < xml.size(); i += chunk) {
    assert(scan.feed(xml.data() + i, std::min(chunk, xml.size() - i)));
  }
  assert(scan.finish());
}

int main() {
  Batch batch;
  Scanner scanner(batch);
  assert(scanner.setQuery("ÁRVÍZTŰRŐ TÜKÖRFÚRÓGÉP"));
  batch.reset(Direction::Forward, {});
  parse(scanner, 0,
        "<html><head><title>ÁRVÍZTŰRŐ TÜKÖRFÚRÓGÉP</title></head><body>"
        "<p>Előszó: árvíz<em>tűrő</em>&#160; Tükörfúrógép után.</p>"
        "<script>ÁRVÍZTŰRŐ TÜKÖRFÚRÓGÉP</script>"
        "<p>ÁRVÍZTŰRŐ TÜKÖRFÚRÓGÉP</p></body></html>");
  assert(batch.size() == 2);
  assert(batch.at(0).start.offset == 8);
  assert(std::strstr(batch.at(0).preview.data(), "után"));
  assert(batch.at(1).start.offset > batch.at(0).end);
  assert(scanner.setQuery("abc"));
  std::string many = "<html><body><p>";
  for (int i = 0; i < 31; ++i) many += "abc ";
  many += "</p></body></html>";
  batch.reset(Direction::Forward, {});
  parse(scanner, 2, many);
  assert(batch.size() == BATCH_SIZE && batch.hasNext() && !batch.hasPrevious());
  const Position anchor = batch.at(batch.size() - 1).start;
  assert(anchor.offset == 44);
  batch.reset(Direction::Forward, anchor);
  parse(scanner, 2, many, 1);
  assert(batch.size() == BATCH_SIZE && batch.at(0).start.offset == 48);
  assert(batch.hasPrevious() && batch.hasNext());
  const Position back = batch.at(0).start;
  batch.reset(Direction::Previous, back);
  parse(scanner, 2, many);
  assert(batch.size() == BATCH_SIZE && batch.at(0).start.offset == 0);
  assert(!batch.hasPrevious() && batch.hasNext());
  assert(scanner.setQuery("abc def"));
  batch.reset(Direction::Forward, {});
  parse(scanner, 0, "<html><body><p>abc</p><p>def</p><p>abc\r\n def</p></body></html>");
  assert(batch.size() == 1 && batch.at(0).start.offset == 6);
  assert(scanner.setQuery("ŐR"));
  batch.reset(Direction::Forward, {});
  parse(scanner, 3, "<html><body><p>o&#x30B;r őr OR</p></body></html>", 1);
  assert(batch.size() == 2 && batch.at(0).start.offset == 0 && batch.at(0).end == 3);
  assert(batch.at(1).start.offset == 4 && batch.at(1).end == 6);
  assert(scanner.setQuery("o\xCC\x8B" "r"));
  batch.reset(Direction::Forward, {});
  parse(scanner, 4, "<html><body><p>ŐR</p></body></html>");
  assert(batch.size() == 1 && batch.at(0).start.spine == 4);
  assert(scanner.setQuery("abc"));
  batch.reset(Direction::Forward, {});
  parse(scanner, 0, "<html><body>abc</body></html>");
  parse(scanner, 1, "<html><body><p>ab<em>c</em></p></body></html>");
  assert(batch.size() == 2 && batch.at(1).start.spine == 1);
  batch.reset(Direction::Forward, {});
  parse(scanner, 0,
        "<html xmlns:epub=\"http://www.idpf.org/2007/ops\"><body>"
        "<p><span hidden=\"hidden\">abc<em>abc</em><script>abc</script></span>"
        "<span style=\" DISPLAY : none ! important; display:block\">abc</span>"
        "<span role=\"doc-pagebreak\">abc</span><span epub:type=\"pagebreak\">abc</span>"
        "abc <span style=\"display:none;display:inline\">abc</span></p></body></html>", 1);
  assert(batch.size() == 2 && batch.at(0).start.offset == 15 && batch.at(1).start.offset == 19);
  assert(scanner.begin(2));
  assert(scanner.feed("<html><body>", 12));
  assert(!scanner.finish());
  assert(!scanner.setQuery("   "));
  std::puts("EPUB search: UTF-8 accents, chunked XML, offsets, hidden text, excerpts and batches PASS");
}
