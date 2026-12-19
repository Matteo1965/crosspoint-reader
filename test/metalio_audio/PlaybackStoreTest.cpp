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
  std::puts("SD playback store: per-track resume, file identity, volume, write failure, natural previous/next, directory boundaries, last-track resume and identity PASS");
}
