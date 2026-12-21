#include "Mp3Artwork.h"
#include <HalMemory.h>
#include <HalStorage.h>
#include <JpegToBmpConverter.h>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>

using Bytes = std::vector<uint8_t>;
namespace {
void write(const std::string& path, const Bytes& data) {
  std::ofstream out(fake::physical(path), std::ios::binary);
  out.write(reinterpret_cast<const char*>(data.data()), data.size());
  assert(out.good());
}
void append(Bytes& target, const Bytes& other) { target.insert(target.end(), other.begin(), other.end()); }
Bytes id3(const Bytes& jpeg) {
  Bytes payload{0, 'i', 'm', 'a', 'g', 'e', '/', 'j', 'p', 'e', 'g', 0, 3, 0};
  append(payload, jpeg);
  assert(payload.size() < 128);
  Bytes frames{'A', 'P', 'I', 'C', 0, 0, 0, static_cast<uint8_t>(payload.size()), 0, 0};
  append(frames, payload);
  assert(frames.size() < 128);
  Bytes file{'I', 'D', '3', 3, 0, 0, 0, 0, 0, static_cast<uint8_t>(frames.size())};
  append(file, frames);
  return file;
}
std::string cached() {
  std::ifstream in(fake::physical(Mp3Artwork::CACHE_PATH));
  return std::string(std::istreambuf_iterator<char>(in), {});
}
}
int main(int argc, char** argv) {
  assert(argc == 2);
  fake::sdRoot = argv[1];
  std::filesystem::create_directories(fake::physical("/books/test"));
  const std::string song = "/books/test/1.mp3", plain = "/books/test/2.mp3";
  const Bytes jpeg{0xff, 0xd8, 0xff, 1, 2, 3, 4, 5};
  const Bytes png{137, 80, 78, 71, 13, 10, 26, 10};
  write(song, id3(jpeg));
  write(plain, {0xff, 0xfb, 0x90, 0x44});
  write("/books/test/cover.png", png);
  Mp3Artwork art;
  art.load(song);
  assert(art.hasCover() && cached() == "Jj" && fake::jpegCalls == 1 && fake::pngCalls == 0);
  assert(fake::grayCalls == 1);
  assert(!Storage.exists("/.crosspoint/audio/.mp3-player-cover-source.tmp"));
  fake::failGray = true;
  art.load(song);
  assert(art.hasCover() && cached() == "J");
  fake::failGray = false;
  fake::failJpeg = true;
  art.load(song);
  assert(art.hasCover() && cached() == "Pp");
  art.load(plain);
  assert(art.hasCover() && cached() == "Pp" && art.tags().picture.format == Mp3Metadata::ImageFormat::None);
  fake::failAllocation = true;
  art.load(song);
  assert(!art.hasCover() && !Storage.exists(Mp3Artwork::CACHE_PATH));
  fake::failAllocation = false;
  Storage.remove("/books/test/cover.png");
  art.load(plain);
  assert(!art.hasCover());
  fake::failJpeg = false;
  art.load(song);
  assert(art.hasCover());
  Mp3Artwork thumb("/.crosspoint/audio/.library-0.bmp", 240, 240);
  thumb.load(song);
  assert(thumb.hasCover() && Storage.exists(thumb.cachePath()) && cached() == "Jj");
  thumb.clear();
  assert(!Storage.exists(thumb.cachePath()) && art.hasCover() && cached() == "Jj");
  art.clear();
  assert(!art.hasCover() && !Storage.exists(Mp3Artwork::CACHE_PATH));
  assert(fake::allocations == 0 && fake::openFiles == 0);
  std::puts("Artwork: embedded priority, native grayscale twin, 1-bit fallback, sidecar fallback, allocation failure and cleanup PASS");
}
