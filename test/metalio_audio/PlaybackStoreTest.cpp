#include "Mp3PlaybackStore.h"
#include <HalStorage.h>
#include <FsHelpers.h>
#include <cassert>
#include <fstream>
#include <cstdio>
using namespace Mp3PlaybackStore;
int main(int argc, char** argv) {
  assert(argc == 2);
  fake::sdRoot = argv[1];
  std::filesystem::create_directories(fake::physical("/audiobooks/Book"));
  const std::string a = "/audiobooks/Book/1.mp3", b = "/audiobooks/Book/2.MP3", c = "/audiobooks/Book/10.mp3";
  for (const auto& track : {a, b, c, std::string("/audiobooks/Book/.3.mp3"), std::string("/audiobooks/Book/3.txt")})
    std::ofstream(fake::physical(track)) << "test audio";
  std::filesystem::create_directories(fake::physical("/audiobooks/Book/4.mp3"));
  assert(loadVolume() == 50 && loadPosition(a) == 0);
  assert(saveVolume(65) && loadVolume() == 65);
  assert(savePosition(a, 1234) && loadPosition(a) == 1234);
  assert(savePosition(b, 23) && loadPosition(b) == 23 && loadPosition(a) == 1234);
  fake::failReplace = true;
  assert(!savePosition(a, 55) && loadPosition(a) == 1234);
  assert(!saveVolume(10) && loadVolume() == 65);
  fake::failReplace = false;
  assert(nextTrack(a) == b && nextTrack(b) == c && nextTrack(c).empty());
  assert(previousTrack(c) == b && previousTrack(b) == a && previousTrack(a).empty());
  auto page = chapterPage(b, "2.MP3", PageDirection::FromAnchor, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == 2 && page.names[0] == "2.MP3" && page.names[1] == "10.mp3");
  assert(page.hasPrevious && !page.hasNext);
  std::filesystem::create_directories(fake::physical("/many"));
  const std::string many = "/many/10.mp3";
  for (int i = 20; i >= 1; --i) {
    std::ofstream(fake::physical("/many/" + std::to_string(i) + ".mp3")) << "mp3";
  }
  std::ofstream(fake::physical("/many/.9.mp3")) << "hidden";
  std::ofstream(fake::physical("/many/12.txt")) << "non-audio";
  std::filesystem::create_directories(fake::physical("/many/13.MP3"));
  page = chapterPage(many, "10.mp3", PageDirection::FromAnchor, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == CHAPTER_LANDSCAPE_PAGE_SIZE && page.names[0] == "10.mp3" && page.names[4] == "14.mp3");
  assert(page.hasPrevious && page.hasNext);
  page = chapterPage(many, page.names[4], PageDirection::After, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == 5 && page.names[0] == "15.mp3" && page.names[4] == "19.mp3");
  assert(page.hasPrevious && page.hasNext);
  page = chapterPage(many, page.names[4], PageDirection::After, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == 1 && page.names[0] == "20.mp3" && page.hasPrevious && !page.hasNext);
  page = chapterPage(many, page.names[0], PageDirection::Before, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == 5 && page.names[0] == "15.mp3" && page.names[4] == "19.mp3");
  page = chapterPage(many, page.names[0], PageDirection::Before, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == 5 && page.names[0] == "10.mp3" && page.names[4] == "14.mp3");
  page = chapterPage(many, page.names[0], PageDirection::Before, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == 5 && page.names[0] == "5.mp3" && page.names[4] == "9.mp3");
  page = chapterPage(many, page.names[0], PageDirection::Before, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.count == 4 && page.names[0] == "1.mp3" && page.names[3] == "4.mp3");
  assert(!page.hasPrevious && page.hasNext);
  assert(chapterPage(many, "20.mp3", PageDirection::After, CHAPTER_LANDSCAPE_PAGE_SIZE).count == 0);
  assert(chapterPage(many, "1.mp3", PageDirection::Before, CHAPTER_LANDSCAPE_PAGE_SIZE).count == 0);
  assert(chapterPage("/missing/1.mp3", "1.mp3", PageDirection::FromAnchor, CHAPTER_LANDSCAPE_PAGE_SIZE).count == 0);
  page = chapterPage(many, "1.mp3", PageDirection::FromAnchor, CHAPTER_PAGE_SIZE);
  assert(page.count == 10 && page.names[0] == "1.mp3" && page.names[9] == "10.mp3");
  assert(!page.hasPrevious && page.hasNext);
  page = chapterPage(many, page.names[9], PageDirection::After, CHAPTER_PAGE_SIZE);
  assert(page.count == 10 && page.names[0] == "11.mp3" && page.names[9] == "20.mp3");
  assert(page.hasPrevious && !page.hasNext);
  page = chapterPage(many, page.names[0], PageDirection::Before, CHAPTER_PAGE_SIZE);
  assert(page.count == 10 && page.names[0] == "1.mp3" && page.names[9] == "10.mp3");
  assert(!page.hasPrevious && page.hasNext);
  assert(chapterPage(many, "1.mp3", PageDirection::FromAnchor, 99).count == 10);
  assert(chapterPage(many, "1.mp3", PageDirection::FromAnchor, 0).count == 0);
  // Natural ties still have a strict bytewise order, as in previous/next.
  std::ofstream(fake::physical("/many/01.MP3")) << "tie";
  page = chapterPage(many, "01.MP3", PageDirection::FromAnchor, CHAPTER_LANDSCAPE_PAGE_SIZE);
  assert(page.names[0] == "01.MP3" && page.names[1] == "1.mp3");
  assert(nextTrack("/many/01.MP3") == "/many/1.mp3");
  assert(fake::openFiles == 0);

  const std::string other = "/audiobooks/single.mp3";
  std::ofstream(fake::physical(other)) << "another book";
  assert(previousTrack(other).empty() && nextTrack(other).empty());
  assert(loadLastTrack().path.empty());
  assert(saveLastTrack(b, true, true));
  auto last = loadLastTrack();
  assert(last.path == b && last.active && last.bluetooth);
  fake::failReplace = true;
  assert(!saveLastTrack(b, false, false) && loadLastTrack().active && loadLastTrack().bluetooth);
  fake::failReplace = false;
  assert(saveLastTrack(b, false, true));
  last = loadLastTrack();
  assert(last.path == b && !last.active && last.bluetooth);
  assert(!saveLastTrack("/audiobooks/Book/3.txt", true, false));
  assert(saveLastTrack(a, true, false));
  assert(savePosition(b, 0) && loadPosition(b) == 0);
  std::ofstream(fake::physical(a), std::ios::app) << "changed";
  assert(loadPosition(a) == 0 && loadLastTrack().path.empty());
  assert(fake::openFiles == 0);
  std::puts("SD playback store: per-track resume, file identity, volume, write failure, natural previous/next, directory boundaries, bounded chapter pages, last-track resume and identity PASS");
}
