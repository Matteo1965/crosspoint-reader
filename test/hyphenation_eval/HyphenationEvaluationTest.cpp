#include <Utf8.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "lib/Epub/Epub/hyphenation/Hyphenator.h"
#include "lib/Epub/Epub/hyphenation/HyphenationCommon.h"
#include "lib/Epub/Epub/hyphenation/LanguageHyphenator.h"
#include "lib/Epub/Epub/hyphenation/LanguageRegistry.h"

#ifndef HYPHENATION_RESOURCES_DIR
#error "HYPHENATION_RESOURCES_DIR must be defined by the build system"
#endif

namespace {

struct TestCase {
  std::string word;
  std::string hyphenated;
  std::vector<size_t> expectedPositions;
  int frequency;
};

struct EvaluationResult {
  int truePositives = 0;
  int falsePositives = 0;
  int falseNegatives = 0;
  double precision = 0.0;
  double recall = 0.0;
  double f1Score = 0.0;
  double weightedScore = 0.0;
};

std::vector<size_t> expectedPositionsFromAnnotatedWord(const std::string& annotated) {
  std::vector<size_t> positions;
  const unsigned char* ptr = reinterpret_cast<const unsigned char*>(annotated.c_str());
  size_t codepointIndex = 0;

  while (*ptr != 0) {
    if (*ptr == '=') {
      positions.push_back(codepointIndex);
      ++ptr;
      continue;
    }

    utf8NextCodepoint(&ptr);
    ++codepointIndex;
  }

  return positions;
}

std::vector<TestCase> loadTestData(const std::string& filename) {
  std::vector<TestCase> testCases;
  std::ifstream file(filename);

  if (!file.is_open()) {
    return testCases;
  }

  std::string line;
  while (std::getline(file, line)) {
    if (line.empty() || line[0] == '#') {
      continue;
    }

    std::istringstream iss(line);
    std::string word, hyphenated, freqStr;

    if (std::getline(iss, word, '|') && std::getline(iss, hyphenated, '|') && std::getline(iss, freqStr, '|')) {
      TestCase testCase;
      testCase.word = word;
      testCase.hyphenated = hyphenated;
      testCase.frequency = std::stoi(freqStr);
      testCase.expectedPositions = expectedPositionsFromAnnotatedWord(hyphenated);
      testCases.push_back(testCase);
    }
  }

  return testCases;
}

std::string positionsToHyphenated(const std::string& word, const std::vector<size_t>& positions) {
  std::string result;
  std::vector<size_t> sortedPositions = positions;
  std::sort(sortedPositions.begin(), sortedPositions.end());

  const unsigned char* ptr = reinterpret_cast<const unsigned char*>(word.c_str());
  size_t codepointIndex = 0;
  size_t posIdx = 0;

  while (*ptr != 0) {
    while (posIdx < sortedPositions.size() && sortedPositions[posIdx] == codepointIndex) {
      result.push_back('=');
      ++posIdx;
    }

    const unsigned char* current = ptr;
    utf8NextCodepoint(&ptr);
    result.append(reinterpret_cast<const char*>(current), reinterpret_cast<const char*>(ptr));
    ++codepointIndex;
  }

  while (posIdx < sortedPositions.size() && sortedPositions[posIdx] == codepointIndex) {
    result.push_back('=');
    ++posIdx;
  }

  return result;
}

std::vector<size_t> hyphenateWordWithHyphenator(const std::string& word, const LanguageHyphenator& hyphenator) {
  auto cps = collectCodepoints(word);
  trimSurroundingPunctuationAndFootnote(cps);
  return hyphenator.breakIndexes(cps);
}

EvaluationResult evaluateWord(const TestCase& testCase, const std::vector<size_t>& actualPositions) {
  EvaluationResult result;

  std::vector<size_t> expected = testCase.expectedPositions;
  std::vector<size_t> actual = actualPositions;

  std::sort(expected.begin(), expected.end());
  std::sort(actual.begin(), actual.end());

  for (size_t pos : actual) {
    if (std::find(expected.begin(), expected.end(), pos) != expected.end()) {
      result.truePositives++;
    } else {
      result.falsePositives++;
    }
  }

  for (size_t pos : expected) {
    if (std::find(actual.begin(), actual.end(), pos) == actual.end()) {
      result.falseNegatives++;
    }
  }

  if (result.truePositives + result.falsePositives > 0) {
    result.precision = static_cast<double>(result.truePositives) / (result.truePositives + result.falsePositives);
  }

  if (result.truePositives + result.falseNegatives > 0) {
    result.recall = static_cast<double>(result.truePositives) / (result.truePositives + result.falseNegatives);
  }

  if (result.precision + result.recall > 0) {
    result.f1Score = 2 * result.precision * result.recall / (result.precision + result.recall);
  }

  // Treat words with no expected and no actual hyphenation marks as perfect.
  if (expected.empty() && actual.empty()) {
    result.precision = 1.0;
    result.recall = 1.0;
    result.f1Score = 1.0;
  }

  double fpPenalty = 2.0;
  double fnPenalty = 1.0;
  int totalErrors = result.falsePositives * fpPenalty + result.falseNegatives * fnPenalty;
  int totalPossible = static_cast<int>(expected.size() * fpPenalty);

  if (totalPossible > 0) {
    result.weightedScore = 1.0 - (static_cast<double>(totalErrors) / totalPossible);
    result.weightedScore = std::max(0.0, result.weightedScore);
  } else if (result.falsePositives == 0) {
    result.weightedScore = 1.0;
  }

  return result;
}

// Runs the evaluation for a single language and asserts the per-word average F1
// is at or above `minF1Percent`. Thresholds are set ~1pp below measured
// baselines so unrelated tweaks don't fail CI but real regressions still trip.
void runLanguageEval(const char* langName, const char* primaryTag, const char* resourceFile, double minF1Percent) {
  const auto* hyphenator = getLanguageHyphenatorForPrimaryTag(primaryTag);
  ASSERT_NE(hyphenator, nullptr) << "No hyphenator registered for tag: " << primaryTag;

  std::string path = std::string(HYPHENATION_RESOURCES_DIR) + "/" + resourceFile;
  std::vector<TestCase> testCases = loadTestData(path);
  ASSERT_FALSE(testCases.empty()) << "No test cases loaded from " << path;

  double totalF1 = 0.0;
  std::vector<std::pair<TestCase, EvaluationResult>> imperfect;

  for (const auto& tc : testCases) {
    std::vector<size_t> actual = hyphenateWordWithHyphenator(tc.word, *hyphenator);
    EvaluationResult res = evaluateWord(tc, actual);
    totalF1 += res.f1Score;
    if (res.weightedScore < 0.999999) {
      imperfect.emplace_back(tc, res);
    }
  }

  double averageF1Percent = totalF1 / testCases.size() * 100.0;
  ::testing::Test::RecordProperty("avg_f1_percent", std::to_string(averageF1Percent));
  ::testing::Test::RecordProperty("test_cases", std::to_string(testCases.size()));

  std::cout << langName << ": F1=" << averageF1Percent << "% (threshold " << minF1Percent << "%, " << testCases.size()
            << " cases)\n";

  if (averageF1Percent < minF1Percent) {
    std::sort(imperfect.begin(), imperfect.end(),
              [](const auto& a, const auto& b) { return a.second.weightedScore < b.second.weightedScore; });
    std::cout << "Worst cases for " << langName << ":\n";
    int show = std::min<int>(10, static_cast<int>(imperfect.size()));
    for (int i = 0; i < show; ++i) {
      const TestCase& tc = imperfect[i].first;
      std::vector<size_t> actual = hyphenateWordWithHyphenator(tc.word, *hyphenator);
      std::cout << "  " << tc.word << " | expected=" << tc.hyphenated
                << " | got=" << positionsToHyphenated(tc.word, actual) << "\n";
    }
  }

  EXPECT_GE(averageF1Percent, minF1Percent) << "Hyphenation quality regressed for " << langName;
}

}  // namespace

TEST(HyphenationEval, English) { runLanguageEval("english", "en", "english_hyphenation_tests.txt", 98.10); }


TEST(HungarianHyphenation, Cphun224CompoundGuards) {
  using Replacement = Hyphenator::Replacement;
  // A compound boundary after "meg" is real; it must not be rewritten as
  // the doubled "ggy" consonant (megy-győzzék is wrong).
  for (const auto& word : {"meggyaláz", "meggyalázta", "meggyámolít", "meggyámolította",
                           "meggyanúsít", "meggyanúsították", "meggyarapít", "meggyarapodik",
                           "meggyászol", "meggyászolta", "meggyávul", "meggyávult",
                           "meggyengít", "meggyengül", "meggyengítette", "meggyepál", "meggyepálta",
                           "meggyilkol", "meggyilkolta", "meggyilkolták", "meggyilkolásával",
                           "Meggyilkolásának", "meggyógyít", "meggyógyul", "meggyógyította",
                           "meggyomlál", "meggyomlálta", "meggyón", "meggyónta",
                           "meggyorsít", "meggyorsul", "meggyorsította", "meggyökerezik",
                           "meggyökerezett", "meggyömöszöl", "meggyömöszölte", "meggyötör",
                           "meggyötört", "meggyötrődik", "meggyőz", "meggyőzzék", "meggyőző",
                           "meggyőződés", "meggyőzhető", "meggyújt", "meggyújtotta", "meggyújtották",
                           "meggyullad", "meggyulladt", "meggyúr", "meggyúrta", "meggyűjt",
                           "meggyűjtötte", "meggyűlik", "meggyűlt", "meggyűlöl", "meggyűlölte",
                           "meggyűr", "meggyűrődik"}) {
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(word, false, "hu");
    const auto boundary = std::find_if(breaks.begin(), breaks.end(),
                                      [](const auto& b) { return b.byteOffset == 3; });
    EXPECT_NE(boundary, breaks.end()) << word;
    if (boundary != breaks.end()) EXPECT_EQ(boundary->replacement, Replacement::None) << word;
    // At the meg|gy... boundary the replacement would incorrectly create
    // "megy-gy..." instead of the genuine compound split "meg-gy...".
    EXPECT_FALSE(std::any_of(breaks.begin(), breaks.end(), [](const auto& b) {
      return b.byteOffset == 3 && b.replacement == Replacement::AppendY;
    })) << word;
  }
  // Real geminate multigraphs retain their extended reconstruction rule.
  for (const auto* word : {"meggyes", "meggyet", "meggyek"}) {
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(word, false, "hu");
    EXPECT_TRUE(std::any_of(breaks.begin(), breaks.end(), [](const auto& b) {
      return b.byteOffset == 3 && b.replacement == Replacement::AppendY;
    })) << word;
  }
}

TEST(HungarianHyphenation, NumeralCompoundNyBoundary) {
  using Replacement = Hyphenator::Replacement;
  struct Case { const char* word; size_t boundary; };
  const Case cases[] = {
      {"tizennyolc", 5}, {"Tizennyolc", 5}, {"tizennyolcadik", 5},
      {"harmincnyolc", 7}, {"negyvennyolc", 7}, {"ötvennyolc", 6},
      {"hatvannyolc", 6}, {"hetvennyolc", 6}, {"nyolcvannyolc", 8},
      {"nyolcvannyolcan", 8}, {"kilencvennyolc", 9},
  };
  for (const auto& tc : cases) {
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(tc.word, false, "hu");
    EXPECT_TRUE(std::any_of(breaks.begin(), breaks.end(), [&](const auto& b) {
      return b.byteOffset == tc.boundary && b.replacement == Replacement::None && b.requiresInsertedHyphen;
    })) << tc.word;
    EXPECT_FALSE(std::any_of(breaks.begin(), breaks.end(), [&](const auto& b) {
      return b.byteOffset == tc.boundary && b.replacement != Replacement::None;
    })) << tc.word;
  }
  const auto mennyi = Hyphenator::breakOffsetsForLanguageExtended("mennyi", false, "hu");
  EXPECT_TRUE(std::any_of(mennyi.begin(), mennyi.end(), [](const auto& b) {
    return b.byteOffset == 3 && b.replacement == Replacement::AppendY;
  }));
}

TEST(HungarianHyphenation, MaganCompoundNyBoundary) {
  using Replacement = Hyphenator::Replacement;
  const size_t split = std::string("magán").size();
  for (const auto* word : {"magánnyomozó", "Magánnyomozó", "MAGÁNNYOMOZÓ", "magánnyomozónak",
                           "magánnyomozóval", "magánnyomozók", "magánnyomozás", "magánnyomozással",
                           "magánnyugdíj", "Magánnyugdíj", "MAGÁNNYUGDÍJ", "magánnyugdíjat",
                           "magánnyugdíjpénztár", "magánnyugdíjpénztári",
                           "magánnyelvtanár", "Magánnyelvtanár", "MAGÁNNYELVTANÁR",
                           "magánnyelvtanárok", "magánnyelvtanárnak", "magánnyelvtanárral"}) {
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(word, false, "hu");
    EXPECT_TRUE(std::any_of(breaks.begin(), breaks.end(), [split](const auto& b) {
      return b.byteOffset == split && b.replacement == Replacement::None && b.requiresInsertedHyphen;
    })) << word;
    EXPECT_FALSE(std::any_of(breaks.begin(), breaks.end(), [split](const auto& b) {
      return b.byteOffset == split && b.replacement != Replacement::None;
    })) << word;
  }
  for (const auto* word : {"mennyi", "könnyű", "annyi"}) {
    const size_t geminateSplit = std::string(word).find("nny") + 1;
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(word, false, "hu");
    EXPECT_TRUE(std::any_of(breaks.begin(), breaks.end(), [geminateSplit](const auto& b) {
      return b.byteOffset == geminateSplit && b.replacement == Replacement::AppendY;
    })) << word;
  }
}

TEST(HungarianHyphenation, AdditionalCompoundMultigraphBoundaries) {
  using Replacement = Hyphenator::Replacement;
  struct Case { const char* word; const char* left; };
  const Case cases[] = {
      {"kisszék", "kis"}, {"kisszámú", "kis"}, {"kisszériás", "kis"},
      {"kisszínpad", "kis"}, {"hússzelet", "hús"}, {"vasszerkezet", "vas"},
      {"gázszámla", "gáz"}, {"gázszámlát", "gáz"}, {"városszéli", "város"},
      {"oroszszótár", "orosz"}, {"egyesszám", "egyes"}, {"többesszám", "többes"},
      {"mézzselé", "méz"}, {"gázzsámoly", "gáz"}, {"tűzzsonglőr", "tűz"},
      {"pénzzsák", "pénz"}, {"rézzsindely", "réz"},
      {"jéggyertya", "jég"}, {"jéggyártás", "jég"}, {"léggyökér", "lég"},
      {"léggyökerek", "lég"}, {"céggyűlés", "cég"}, {"virággyűjtés", "virág"},
      {"meggyőz", "meg"}, {"meggyullad", "meg"},
      {"Kisszínpad", "Kis"}, {"MÉZZSELÉ", "MÉZ"}, {"JÉGGYÁRTÁS", "JÉG"},
      {"vasszerkezetek", "vas"}, {"pénzzsákok", "pénz"}, {"céggyűlésen", "cég"},
  };
  for (const auto& tc : cases) {
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(tc.word, false, "hu");
    const size_t split = std::string(tc.left).size();
    EXPECT_TRUE(std::any_of(breaks.begin(), breaks.end(), [split](const auto& b) {
      return b.byteOffset == split && b.replacement == Replacement::None && b.requiresInsertedHyphen;
    })) << tc.word;
    EXPECT_FALSE(std::any_of(breaks.begin(), breaks.end(), [split](const auto& b) {
      return b.byteOffset == split && b.replacement != Replacement::None;
    })) << tc.word;
  }
  // The compact spelling retains its normal reconstruction (orosz-szótár).
  const auto compact = Hyphenator::breakOffsetsForLanguageExtended("orosszótár", false, "hu");
  EXPECT_TRUE(std::any_of(compact.begin(), compact.end(), [](const auto& b) {
    return b.byteOffset == 4 && b.replacement == Replacement::AppendZ && b.requiresInsertedHyphen;
  }));
  struct GeminateCase { const char* word; const char* compact; Replacement replacement; };
  const GeminateCase genuine[] = {
      {"hosszú", "ssz", Replacement::AppendZ}, {"asszony", "ssz", Replacement::AppendZ},
      {"meggyes", "ggy", Replacement::AppendY}, {"mennyi", "nny", Replacement::AppendY},
      {"rizzsel", "zzs", Replacement::AppendS}, {"rúzzsal", "zzs", Replacement::AppendS},
  };
  for (const auto& tc : genuine) {
    const auto split = std::string(tc.word).find(tc.compact) + 1;
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(tc.word, false, "hu");
    EXPECT_TRUE(std::any_of(breaks.begin(), breaks.end(), [&](const auto& b) {
      return b.byteOffset == split && b.replacement == tc.replacement;
    })) << tc.word;
  }
}

TEST(HungarianHyphenation, OnlyEnglishAndHungarianRegistered) {
  EXPECT_EQ(getLanguageEntries().size, 2u);
  EXPECT_NE(getLanguageHyphenatorForPrimaryTag("en"), nullptr);
  EXPECT_NE(getLanguageHyphenatorForPrimaryTag("hu"), nullptr);
  for (const char* tag : {"de", "fr", "it", "es", "pt", "pl", "sv", "fi", "ru", "uk"}) {
    EXPECT_EQ(getLanguageHyphenatorForPrimaryTag(tag), nullptr) << tag;
  }
}

// Regression coverage for the full Kobalt Hungarian Edition curated family set.
// This includes prefixed forms omitted by the original CPHUN/Picco migration.
TEST(HungarianHyphenation, KobaltCuratedCompoundFamilies) {
  struct Case { const char* word; const char* left; };
  static constexpr Case cases[] = {
      {"meggyull", "meg"},
      {"meggyújt", "meg"},
      {"meggyón", "meg"},
      {"meggyőz", "meg"},
      {"meggyaláz", "meg"},
      {"kisszék", "kis"},
      {"kisszoba", "kis"},
      {"kisszekrény", "kis"},
      {"ruhásszekrény", "ruhás"},
      {"vasszeg", "vas"},
      {"cipősszekrény", "cipős"},
      {"hússzelet", "hús"},
      {"ideggyógyász", "ideg"},
      {"gyorsszolgálat", "gyors"},
      {"gyorssztráda", "gyors"},
      {"gyorssztrádá", "gyors"},
      {"okosszemüveg", "okos"},
      {"nyolccsillag", "nyolc"},
      {"arccsont", "arc"},
      {"színnyom", "szín"},
      {"tánccsoport", "tánc"},
      {"habarcsszerű", "habarcs"},
      {"leggyors", "leg"},
      {"rosszindulat", "rossz"},
      {"rosszíz", "rossz"},
      {"elad", "el"},
      {"eles", "el"},
      {"elakad", "el"},
      {"megad", "meg"},
      {"megír", "meg"},
      {"felad", "fel"},
      {"felemel", "fel"},
      {"fölemel", "föl"},
      {"föláll", "föl"},
      {"lead", "le"},
      {"leír", "le"},
      {"bead", "be"},
      {"beír", "be"},
      {"kiad", "ki"},
      {"kiír", "ki"},
      {"átad", "át"},
      {"átve", "át"},
      {"átutal", "át"},
      {"átértékel", "át"},
      {"átalszik", "át"},
      {"átalud", "át"},
      {"ráad", "rá"},
      {"ráír", "rá"},
      {"aláír", "alá"},
      {"aláad", "alá"},
      {"túlad", "túl"},
      {"túlír", "túl"},
      {"utóirat", "utó"},
      {"utóhang", "utó"},
      {"idead", "ide"},
      {"ideér", "ide"},
      {"odaad", "oda"},
      {"odaér", "oda"},
      {"előad", "elő"},
      {"előír", "elő"},
      {"szétad", "szét"},
      {"szétes", "szét"},
  };
  using Replacement = Hyphenator::Replacement;
  for (const auto& tc : cases) {
    const auto breaks = Hyphenator::breakOffsetsForLanguageExtended(tc.word, false, "hu");
    const size_t split = std::string(tc.left).size();  // UTF-8 byte offset, including accents
    const auto it = std::find_if(breaks.begin(), breaks.end(), [split](const auto& b) {
      return b.byteOffset == split;
    });
    ASSERT_NE(it, breaks.end()) << tc.word;
    if (it != breaks.end()) {
      EXPECT_EQ(it->replacement, Replacement::None) << tc.word;
      EXPECT_TRUE(it->requiresInsertedHyphen) << tc.word;
    }
  }
  // A genuine doubled 'ggy' must still reconstruct as megy-gyes.
  const auto natural = Hyphenator::breakOffsetsForLanguageExtended("meggyes", false, "hu");
  EXPECT_TRUE(std::any_of(natural.begin(), natural.end(), [](const auto& b) {
    return b.byteOffset == 3 && b.replacement == Replacement::AppendY;
  }));
}
