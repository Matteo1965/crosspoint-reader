"""Host-stub regression test for native image cache and fallback (not a panel test)."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / "lib/Epub/Epub/blocks/ImageBlock.cpp").read_text()
function = "bool ImageBlock::displayNativeGray" + src.split(
    "bool ImageBlock::displayNativeGray", 1
)[1].split("\n#endif\n\nbool ImageBlock::serialize", 1)[0]
harness = r'''
#include <cassert>
#include <map>
#include <optional>
#include <string>
#define CROSSPOINT_GRAY_UI 1
struct Data { int w=0, h=0, bpp=8; unsigned bytes=100; bool bad=false; };
std::map<std::string,Data> files;
bool convertOk=true, fullRequired=false, displayOk=true, caps=true;
int converts=0, shows=0;
struct HalFile {
  std::string name;
  bool close() { return true; }
  unsigned size() const { return files.at(name).bytes; }
};
struct {
  bool exists(const char* n) { return files.count(n); }
  bool remove(const char* n) { return files.erase(n); }
  bool rename(const char* a,const char* b) {
    if (!exists(a) || exists(b)) return false;
    files[b]=files[a]; files.erase(a); return true;
  }
  bool openFileForRead(const char*,const std::string& n,HalFile& f) {
    if (!exists(n.c_str())) return false;
    f.name=n; return true;
  }
  bool openFileForWrite(const char*,const std::string& n,HalFile& f) {
    f.name=n; files[n]=Data{}; return true;
  }
} Storage;
enum class BmpReaderError { Ok, Bad };
struct Bitmap {
  HalFile& file;
  explicit Bitmap(HalFile& f):file(f){}
  Data data() const {return files.at(file.name);}
  BmpReaderError parseHeaders(){return data().bad?BmpReaderError::Bad:BmpReaderError::Ok;}
  int getBpp() const {return data().bpp;}
  unsigned dataEnd() const {return 100;}
  int getWidth() const {return data().w;}
  int getHeight() const {return data().h;}
};
struct GfxRenderer {
  enum { BW };
  bool hasFrameBuffer() const {return true;}
  int getRenderMode() const {return BW;}
  bool isGrayFrame() const {return false;}
  void physicalRect(int&,int&,int&,int&) {}
  struct PhysicalScope {explicit PhysicalScope(const GfxRenderer&) {}};
  int getScreenWidth() const {return 600;}
  int getScreenHeight() const {return 960;}
  bool displayGray16Bitmap(const Bitmap&,int,int,int,int,int,int,bool compose,bool fast) {
    assert(compose && !fast); ++shows; return displayOk;
  }
};
struct {bool supportsGray16Image(){return caps;}} display;
namespace FsHelpers {
bool hasJpgExtension(const std::string& n){return n.rfind(".jpg")==n.size()-4;}
bool hasPngExtension(const std::string& n){return n.rfind(".png")==n.size()-4;}
}
bool convert(HalFile& out,int w,int h,bool crop){
  assert(!crop); ++converts; files[out.name]={w,h,8,100,false}; return convertOk;
}
struct JpegToBmpConverter {
 static bool jpegFileToGray8BmpStreamWithSize(HalFile&,HalFile& out,int w,int h,bool crop,bool full){
   fullRequired=full; return convert(out,w,h,crop);
 }
};
struct PngToBmpConverter {
 static bool pngFileToGray8BmpStreamWithSize(HalFile&,HalFile& out,int w,int h,bool crop){
   return convert(out,w,h,crop);
 }
};
struct ImageBlock {
  std::string imagePath="cover.jpg",srcPath="cover.jpg";
  int width=500,height=800;
  using ExtractFn=bool(*)(void*,const char*,const char*);
  void* extractCtx=nullptr;
  ExtractFn extractFn=nullptr;
  bool displayNativeGray(GfxRenderer&,int,int) const;
};
'''
checks = r'''
int main(){
  GfxRenderer r; ImageBlock image;
  const auto cache=image.imagePath+".gray8-v1.bmp";
  files[image.imagePath]=Data{};
  assert(image.displayNativeGray(r,0,0) && converts==1 && shows==1 && fullRequired);
  assert(image.displayNativeGray(r,0,0) && converts==1 && shows==2);
  image.width=480; image.height=768;
  assert(image.displayNativeGray(r,0,0) && converts==2 && files.count(cache)==1);
  files[cache].bad=true;
  assert(image.displayNativeGray(r,0,0) && converts==3);
  files[cache].bytes=99;
  convertOk=false;
  assert(!image.displayNativeGray(r,0,0) && converts==4 && !files.count(cache) && !files.count(cache+".tmp"));
  convertOk=true; displayOk=false;
  assert(!image.displayNativeGray(r,0,0) && converts==5 && files.count(cache));
  displayOk=true;
  assert(image.displayNativeGray(r,0,0) && converts==5);
  caps=false;
  assert(!image.displayNativeGray(r,0,0) && converts==5);
  caps=true;
  assert(!image.displayNativeGray(r,121,0) && converts==5);
  image.imagePath="art.png"; files[image.imagePath]=Data{};
  assert(image.displayNativeGray(r,0,0) && converts==6);
  image.imagePath="absent.jpg";
  assert(!image.displayNativeGray(r,0,0) && converts==6);
}
'''
with tempfile.TemporaryDirectory() as d:
    code=Path(d)/"native.cpp"
    binary=Path(d)/"native"
    code.write_text(harness+function+checks)
    subprocess.run(["g++","-std=c++17","-Wall","-Wextra","-Werror",str(code),"-o",str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print("Native image cache reuse, size changes, failure fallback: PASS")
