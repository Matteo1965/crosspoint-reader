"""Host tests for the actual streaming TOC heading probe; optional EPUB as argv[1]."""
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from zipfile import ZipFile
from collections import defaultdict
from urllib.parse import unquote
from posixpath import dirname, join, normpath

ROOT = Path(__file__).resolve().parents[1]
src = r'''
#include "Epub/parsers/TocHeadingProbe.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

TocHeadingProbe::Matches scan(const std::string& xml,
    const std::vector<std::pair<std::string,std::string>>& entries) {
  TocHeadingProbe probe;
  std::vector<std::string> anchors;
  for (const auto& [id,title] : entries) {
    int index = -1;
    if (!id.empty()) { index = static_cast<int>(anchors.size()); anchors.push_back(id); }
    probe.add(title,index);
  }
  XML_Parser p = XML_ParserCreate(nullptr);
  assert(p);
  probe.attach(p,anchors);
  // Very small chunks exercise split tags, text and UTF-8.
  for (size_t n=0;n<xml.size() && !probe.done(); n+=17) {
    size_t count=std::min<size_t>(17,xml.size()-n);
    assert(XML_Parse(p,xml.data()+n,count,n+count==xml.size())!=XML_STATUS_ERROR);
  }
  XML_ParserFree(p);
  return probe.result();
}

int main(int argc,char** argv) {
  if(argc>1) {
    std::ifstream in(argv[1],std::ios::binary);
    std::string xml((std::istreambuf_iterator<char>(in)),{});
    std::vector<std::pair<std::string,std::string>> entries;
    for(int i=2;i+1<argc;i+=2) entries.emplace_back(argv[i],argv[i+1]);
    std::cout << scan(xml,entries).count << "\n";
    return 0;
  }
  std::string doc="<html><body><p id='first'><b>1.</b></p>"
      "<p id='chapter'><span>ÁR</span><br/><span>VÍZ</span></p>"
      "<p id='unrelated'><b>ÁR VÍZ</b></p>"
      "<p id='wrong'>A normal paragraph, with a different label.</p>"
      "<p class='bold'>Another title-looking paragraph</p>"
      "<h2 id='standard'>Heading</h2>"
      "<p id='hidden' hidden='hidden'>Hidden</p>"
      "<p id='long'>" + std::string(600,'x') + "</p>"
      "<p id='nested'><span hidden='hidden'>Secret</span></p>"
      "<p id='space'>A&#160; B</p></body></html>";
  auto matches = scan(doc,{{"","1."},{"chapter","ÁR  VÍZ"},{"wrong","Not the paragraph"},
                           {"standard","Heading"},{"hidden","Hidden"},{"long",std::string(256,'x')},
                           {"nested","Secret"},{"space","A B"}});
  assert(matches.count==3);
  assert(matches.contains(doc.find("<p id='first'")));
  assert(matches.contains(doc.find("<p id='chapter'")));
  assert(matches.contains(doc.find("<p id='space'")));
  assert(!matches.contains(doc.find("<p id='unrelated'")));
  assert(!matches.contains(doc.find("<h2")));
  assert(scan("<html><body><p>Not the start label</p><p>Title</p></body></html>",
              {{"","Title"}}).count==0);
  assert(scan("<html><body><h2>Title</h2><p>Title</p></body></html>",
              {{"","Title"}}).count==0);
  assert(scan("<html><body><nav><p>Title</p></nav><p>Different</p></body></html>",
              {{"","Title"}}).count==0);
  assert(scan("<html><body><p id='a'>Title</p></body></html>",
              {{"a","Title"},{"a","Title"},{"","Title"}}).count==1);
  assert(scan("<html><body><p>One</p></body></html>",{{"missing","One"}}).count==0);
  assert(scan("<html><body><p id='a'>Title<img src='x'/></p></body></html>",
              {{"a","Title"}}).count==0);
  std::cout<<"TOC headings: PASS\n";
}
'''
with tempfile.TemporaryDirectory() as temp:
    tmp = Path(temp)
    cpp = tmp / "probe.cpp"
    exe = tmp / "probe"
    cpp.write_text(src)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-deprecated-declarations",
                    "-I", str(ROOT / "lib/Epub"), str(cpp),
                    str(ROOT / "lib/Epub/Epub/htmlEntities.cpp"), "-lexpat", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    if len(sys.argv) > 1:
        with ZipFile(sys.argv[1]) as z:
            ncx_path = next(name for name in z.namelist() if name.endswith(".ncx"))
            ncx = ET.fromstring(z.read(ncx_path))
            groups = defaultdict(list)
            for entry in ncx.findall(".//{*}navPoint"):
                src = entry.find("./{*}content").attrib["src"]
                name, _, anchor = unquote(src).partition("#")
                title = entry.find("./{*}navLabel/{*}text").text or ""
                groups[normpath(join(dirname(ncx_path), name))].extend([anchor, title])
            matched = expected = 0
            for name, entries in groups.items():
                sample = tmp / "chapter.xhtml"
                sample.write_bytes(z.read(name))
                result = subprocess.check_output([str(exe), str(sample), *entries], text=True)
                count = int(result)
                matched += count
                expected += len(entries) // 2
                if count != len(entries) // 2:
                    print(f"{name}: {count}/{len(entries)//2}")
            print(f"EPUB TOC paragraph matches: {matched}/{expected}")
            assert matched == expected
