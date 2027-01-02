#include "Hyphenator.h"

#include <Utf8.h>

#include <algorithm>
#include <cassert>
#include <vector>

#include "HyphenationCommon.h"
#include "LanguageHyphenator.h"
#include "LanguageRegistry.h"

const LanguageHyphenator* Hyphenator::cachedHyphenator_ = nullptr;
bool Hyphenator::preferredLanguageIsHungarian_ = false;
bool Hyphenator::hungarianExtended_ = false;

namespace {

// Normalize ISO 639-2 (three-letter) codes to ISO 639-1 (two-letter) codes used by the
// hyphenation registry.  EPUBs may use either form in their dc:language metadata (e.g.
// "eng" instead of "en").  Both the bibliographic ("fre"/"ger") and terminological
// ("fra"/"deu") ISO 639-2 variants are mapped.
struct Iso639Mapping {
  const char* iso639_2;
  const char* iso639_1;
};
static constexpr Iso639Mapping kIso639Mappings[] = {{"eng", "en"}, {"fra", "fr"}, {"fre", "fr"}, {"deu", "de"},
                                                    {"ger", "de"}, {"hun", "hu"}, {"rus", "ru"}, {"spa", "es"}, {"ita", "it"},
                                                    {"ukr", "uk"}, {"swe", "sv"}, {"fin", "fi"}};

// Maps a BCP-47 or ISO 639-2 language tag to a language-specific hyphenator.
const LanguageHyphenator* hyphenatorForLanguage(const std::string& langTag) {
  if (langTag.empty()) return nullptr;

  // Extract primary subtag and normalize to lowercase (e.g., "en-US" -> "en", "ENG" -> "en").
  std::string primary;
  primary.reserve(langTag.size());
  for (char c : langTag) {
    if (c == '-' || c == '_') break;
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    primary.push_back(c);
  }
  if (primary.empty()) return nullptr;

  // Normalize ISO 639-2 three-letter codes to two-letter equivalents.
  for (const auto& mapping : kIso639Mappings) {
    if (primary == mapping.iso639_2) {
      primary = mapping.iso639_1;
      break;
    }
  }

  return getLanguageHyphenatorForPrimaryTag(primary);
}

// Maps a codepoint index back to its byte offset inside the source word.
size_t byteOffsetForIndex(const std::vector<CodepointInfo>& cps, const size_t index) {
  return (index < cps.size()) ? cps[index].byteOffset : (cps.empty() ? 0 : cps.back().byteOffset);
}

// Builds a vector of break information from explicit hyphen markers in the given codepoints.
// Only hyphens that appear between two alphabetic characters are considered valid breaks.
//
// Example: "US-Satellitensystems" (cps: U, S, -, S, a, t, ...)
//   -> finds '-' at index 2 with alphabetic neighbors 'S' and 'S'
//   -> returns one BreakInfo at the byte offset of 'S' (the char after '-'),
//      with requiresInsertedHyphen=false because '-' is already visible.
//
// Example: "Satel\u00ADliten" (soft-hyphen between 'l' and 'l')
//   -> returns one BreakInfo with requiresInsertedHyphen=true (soft-hyphen
//      is invisible and needs a visible '-' when the break is used).
std::vector<Hyphenator::BreakInfo> buildExplicitBreakInfos(const std::vector<CodepointInfo>& cps) {
  std::vector<Hyphenator::BreakInfo> breaks;

  for (size_t i = 1; i + 1 < cps.size(); ++i) {
    const uint32_t cp = cps[i].value;
    if (!isExplicitHyphen(cp) || !isAlphabetic(cps[i - 1].value) || !isAlphabetic(cps[i + 1].value)) {
      continue;
    }
    // Offset points to the next codepoint so rendering starts after the hyphen marker.
    breaks.push_back({cps[i + 1].byteOffset, isSoftHyphen(cp)});
  }

  return breaks;
}

bool isSegmentSeparator(const uint32_t cp) { return isExplicitHyphen(cp) || isApostrophe(cp); }

void appendSegmentPatternBreaks(const std::vector<CodepointInfo>& cps, const LanguageHyphenator& hyphenator,
                                const bool includeFallback, std::vector<Hyphenator::BreakInfo>& outBreaks) {
  size_t segStart = 0;

  for (size_t i = 0; i <= cps.size(); ++i) {
    const bool atEnd = i == cps.size();
    const bool atSeparator = !atEnd && isSegmentSeparator(cps[i].value);
    if (!atEnd && !atSeparator) {
      continue;
    }

    if (i > segStart) {
      std::vector<CodepointInfo> segment(cps.begin() + segStart, cps.begin() + i);
      auto segIndexes = hyphenator.breakIndexes(segment);

      if (includeFallback && segIndexes.empty()) {
        const size_t minPrefix = hyphenator.minPrefix();
        const size_t minSuffix = hyphenator.minSuffix();
        for (size_t idx = minPrefix; idx + minSuffix <= segment.size(); ++idx) {
          segIndexes.push_back(idx);
        }
      }

      for (const size_t idx : segIndexes) {
        assert(idx > 0 && idx < segment.size());
        if (idx == 0 || idx >= segment.size()) continue;
        const size_t cpIdx = segStart + idx;
        if (cpIdx < cps.size()) {
          outBreaks.push_back({cps[cpIdx].byteOffset, true});
        }
      }
    }

    segStart = i + 1;
  }
}

void appendApostropheContractionBreaks(const std::vector<CodepointInfo>& cps,
                                       std::vector<Hyphenator::BreakInfo>& outBreaks) {
  constexpr size_t kMinLeftSegmentLen = 3;
  constexpr size_t kMinRightSegmentLen = 3;
  size_t segmentStart = 0;

  for (size_t i = 0; i < cps.size(); ++i) {
    if (isSegmentSeparator(cps[i].value)) {
      if (isApostrophe(cps[i].value) && i > 0 && i + 1 < cps.size() && isAlphabetic(cps[i - 1].value) &&
          isAlphabetic(cps[i + 1].value)) {
        size_t leftPrefixLen = 0;
        for (size_t j = segmentStart; j < i; ++j) {
          if (isAlphabetic(cps[j].value)) {
            ++leftPrefixLen;
          }
        }

        size_t rightSuffixLen = 0;
        for (size_t j = i + 1; j < cps.size() && !isSegmentSeparator(cps[j].value); ++j) {
          if (isAlphabetic(cps[j].value)) {
            ++rightSuffixLen;
          }
        }

        // Avoid stranding short clitics like "l'"/"d'" or contraction tails like "'ve"/"'re"/"'ll".
        if (leftPrefixLen >= kMinLeftSegmentLen && rightSuffixLen >= kMinRightSegmentLen) {
          outBreaks.push_back({cps[i + 1].byteOffset, false});
        }
      }
      segmentStart = i + 1;
    }
  }
}

bool isHungarianVowel(const uint32_t cp) {
  switch (cp) {
    case 'a':
    case 'A':
    case 0x00E1:
    case 0x00C1:
    case 'e':
    case 'E':
    case 0x00E9:
    case 0x00C9:
    case 'i':
    case 'I':
    case 0x00ED:
    case 0x00CD:
    case 'o':
    case 'O':
    case 0x00F3:
    case 0x00D3:
    case 0x00F6:
    case 0x00D6:
    case 0x0151:
    case 0x0150:
    case 'u':
    case 'U':
    case 0x00FA:
    case 0x00DA:
    case 0x00FC:
    case 0x00DC:
    case 0x0171:
    case 0x0170:
      return true;
    default:
      return false;
  }
}

bool hasHungarianVowel(const std::vector<CodepointInfo>& cps, const size_t begin, const size_t end) {
  for (size_t i = begin; i < end; ++i) {
    if (isHungarianVowel(cps[i].value)) return true;
  }
  return false;
}

uint32_t asciiLower(const uint32_t cp) {
  return (cp >= 'A' && cp <= 'Z') ? cp + ('a' - 'A') : cp;
}

struct HungarianCompoundStemRule {
  const char32_t* left;
  const char32_t* rightStem;
};

static constexpr HungarianCompoundStemRule kHungarianCompoundStemRules[] = {
    // A real meg + gy boundary must not be reconstructed as a doubled gy.
    {U"meg", U"gyaláz"},      {U"meg", U"gyámol"},      {U"meg", U"gyanús"},
    {U"meg", U"gyarap"},      {U"meg", U"gyászol"},     {U"meg", U"gyáv"},
    {U"meg", U"gyeng"},       {U"meg", U"gyepál"},      {U"meg", U"gyilkol"},
    {U"meg", U"gyógy"},       {U"meg", U"gyomlál"},     {U"meg", U"gyón"},
    {U"meg", U"gyors"},       {U"meg", U"gyökerez"},    {U"meg", U"gyömöszöl"},
    {U"meg", U"gyötör"},      {U"meg", U"gyötr"},       {U"meg", U"győz"},
    {U"meg", U"gyújt"},       {U"meg", U"gyull"},       {U"meg", U"gyúr"},
    {U"meg", U"gyűjt"},       {U"meg", U"gyűl"},        {U"meg", U"gyűr"},
    {U"kis", U"szék"},         {U"kis", U"szoba"},
    {U"kis", U"szekrény"},    {U"ruhás", U"szekrény"},   {U"vas", U"szeg"},
    {U"cipős", U"szekrény"},  {U"hús", U"szelet"},      {U"ideg", U"gyógyász"},
    {U"gyors", U"szolgálat"}, {U"okos", U"szemüveg"},    {U"nyolc", U"csillag"},
    {U"arc", U"csont"},       {U"szín", U"nyom"},        {U"tánc", U"csoport"},
    {U"rossz", U"indulat"},    {U"rossz", U"íz"},
    // A real magán + ny boundary is not a doubled ny grapheme.
    {U"magán", U"nyomoz"},     {U"magán", U"nyugdíj"},     {U"magán", U"nyelvtanár"},
    // Compound boundaries that resemble compact doubled multigraphs.
    {U"kis", U"számú"},        {U"kis", U"széri"},        {U"kis", U"színpad"},
    {U"vas", U"szerkezet"},    {U"gáz", U"száml"},        {U"város", U"szél"},
    {U"orosz", U"szótár"},     {U"egyes", U"szám"},       {U"többes", U"szám"},
    {U"méz", U"zselé"},        {U"gáz", U"zsámoly"},      {U"tűz", U"zsonglőr"},
    {U"pénz", U"zsák"},        {U"réz", U"zsindely"},
    {U"jég", U"gyerty"},       {U"jég", U"gyárt"},        {U"lég", U"gyökér"},
    {U"lég", U"gyöker"},       {U"cég", U"gyűl"},         {U"virág", U"gyűjt"},
    // Numeral compounds: n + ny is not a doubled ny grapheme.
    {U"tizen", U"nyolc"},     {U"harminc", U"nyolc"},   {U"negyven", U"nyolc"},
    {U"ötven", U"nyolc"},     {U"hatvan", U"nyolc"},    {U"hetven", U"nyolc"},
    {U"nyolcvan", U"nyolc"},  {U"kilencven", U"nyolc"},
    // Restored from Kobalt Hungarian Edition's curated compound and prefix families.
    // Keep the entire previously validated list: a boundary requires BOTH stems.
    {U"gyors", U"sztráda"},
    {U"gyors", U"sztrádá"},
    {U"habarcs", U"szerű"},
    {U"leg", U"gyors"},
    {U"el", U"ad"},
    {U"el", U"es"},
    {U"el", U"akad"},
    {U"meg", U"ad"},
    {U"meg", U"ír"},
    {U"fel", U"ad"},
    {U"fel", U"emel"},
    {U"föl", U"emel"},
    {U"föl", U"áll"},
    {U"le", U"ad"},
    {U"le", U"ír"},
    {U"be", U"ad"},
    {U"be", U"ír"},
    {U"ki", U"ad"},
    {U"ki", U"ír"},
    {U"át", U"ad"},
    {U"át", U"ve"},
    {U"át", U"utal"},
    {U"át", U"értékel"},
    {U"át", U"alszik"},
    {U"át", U"alud"},
    {U"rá", U"ad"},
    {U"rá", U"ír"},
    {U"alá", U"ír"},
    {U"alá", U"ad"},
    {U"túl", U"ad"},
    {U"túl", U"ír"},
    {U"utó", U"irat"},
    {U"utó", U"hang"},
    {U"ide", U"ad"},
    {U"ide", U"ér"},
    {U"oda", U"ad"},
    {U"oda", U"ér"},
    {U"elő", U"ad"},
    {U"elő", U"ír"},
    {U"szét", U"ad"},
    {U"szét", U"es"},
};

size_t utf32Length(const char32_t* text) {
  size_t length = 0;
  while (text[length] != U'\0') ++length;
  return length;
}

bool matchesHungarianStem(const std::vector<CodepointInfo>& cps, const size_t start, const char32_t* stem) {
  for (size_t i = 0; stem[i] != U'\0'; ++i) {
    if (start + i >= cps.size()) return false;
    if (toLowerLatin(cps[start + i].value) != static_cast<uint32_t>(stem[i])) return false;
  }
  return true;
}

bool isHungarianCompoundBoundary(const std::vector<CodepointInfo>& cps, const size_t split) {
  for (const auto& rule : kHungarianCompoundStemRules) {
    const size_t leftLength = utf32Length(rule.left);
    if (split != leftLength) continue;
    if (!matchesHungarianStem(cps, 0, rule.left)) continue;
    if (matchesHungarianStem(cps, split, rule.rightStem)) return true;
  }
  return false;
}

bool isInsideHungarianCompoundLeft(const std::vector<CodepointInfo>& cps, const size_t split) {
  for (const auto& rule : kHungarianCompoundStemRules) {
    const size_t leftLength = utf32Length(rule.left);
    if (split >= leftLength) continue;
    if (!matchesHungarianStem(cps, 0, rule.left)) continue;
    if (matchesHungarianStem(cps, leftLength, rule.rightStem)) return true;
  }
  return false;
}

void appendHungarianCompoundBoundaryBreaks(const std::vector<CodepointInfo>& cps,
                                            std::vector<Hyphenator::BreakInfo>& outBreaks) {
  for (size_t split = 1; split < cps.size(); ++split) {
    if (isHungarianCompoundBoundary(cps, split)) {
      outBreaks.push_back({byteOffsetForIndex(cps, split), true});
    }
  }
}

size_t hungarianConsonantGraphemeLength(const std::vector<CodepointInfo>& cps, const size_t start) {
  if (start >= cps.size()) return 0;
  const uint32_t first = asciiLower(cps[start].value);
  if (!isAlphabetic(cps[start].value) || isHungarianVowel(cps[start].value)) return 0;

  const uint32_t second = start + 1 < cps.size() ? asciiLower(cps[start + 1].value) : 0;
  const uint32_t third = start + 2 < cps.size() ? asciiLower(cps[start + 2].value) : 0;

  if (first == 'd' && second == 'z' && third == 's') return 3;
  if ((first == 'c' && second == 's') || (first == 'd' && second == 'z') ||
      (first == 'g' && second == 'y') || (first == 'l' && second == 'y') ||
      (first == 'n' && second == 'y') || (first == 's' && second == 'z') ||
      (first == 't' && second == 'y') || (first == 'z' && second == 's')) {
    return 2;
  }
  return 1;
}

// When the user selects a 1-x Hungarian threshold, allow a real one-letter
// first syllable before a Hungarian consonant grapheme + following vowel.
// Example: "eszünk" -> "e-szünk". Liang patterns may omit this break even
// though the selected minimum prefix explicitly permits it.
void appendHungarianSingleLetterPrefixBreak(const std::vector<CodepointInfo>& cps,
                                             const LanguageHyphenator& hyphenator,
                                             std::vector<Hyphenator::BreakInfo>& outBreaks) {
  if (hyphenator.minPrefix() != 1 || cps.size() < 3) return;
  if (cps.size() - 1 < hyphenator.minSuffix()) return;
  if (!isHungarianVowel(cps[0].value)) return;

  const size_t consonantLen = hungarianConsonantGraphemeLength(cps, 1);
  if (consonantLen == 0) return;
  const size_t nextVowel = 1 + consonantLen;
  if (nextVowel >= cps.size() || !isHungarianVowel(cps[nextVowel].value)) return;

  outBreaks.push_back({byteOffsetForIndex(cps, 1), true});
}

// Extended Hungarian replacement hyphenation may add a special break only
// when the compact doubled multi-letter consonant is directly surrounded by
// Hungarian vowels. This keeps real cases such as asszony -> asz-szony while
// rejecting compound-boundary false positives such as rosszfiúi -> rosz-szfiúi.
void appendHungarianExtendedBreaks(const std::vector<CodepointInfo>& cps,
                                   std::vector<Hyphenator::BreakInfo>& outBreaks) {
  struct Rule {
    const char* compact;
    size_t length;
    Hyphenator::Replacement replacement;
  };
  static constexpr Rule rules[] = {
      {"ccs", 3, Hyphenator::Replacement::AppendS},   {"ggy", 3, Hyphenator::Replacement::AppendY},
      {"lly", 3, Hyphenator::Replacement::AppendY},   {"nny", 3, Hyphenator::Replacement::AppendY},
      {"ssz", 3, Hyphenator::Replacement::AppendZ},   {"tty", 3, Hyphenator::Replacement::AppendY},
      {"zzs", 3, Hyphenator::Replacement::AppendS},   {"ddz", 3, Hyphenator::Replacement::AppendZ},
      {"ddzs", 4, Hyphenator::Replacement::AppendZS},
  };

  for (size_t i = 0; i < cps.size(); ++i) {
    for (const auto& rule : rules) {
      if (i + rule.length > cps.size()) continue;
      bool matches = true;
      for (size_t j = 0; j < rule.length; ++j) {
        if (asciiLower(cps[i + j].value) != static_cast<uint32_t>(rule.compact[j])) {
          matches = false;
          break;
        }
      }
      if (!matches) continue;

      // The doubled consonant must be directly between vowels. This excludes
      // rosszfiúi (ssz followed by f) and gally (lly at the end), while allowing
      // asszony, asszonnyal, hosszú, mennyi, meccsen and gallyak.
      if (i == 0 || i + rule.length >= cps.size()) continue;
      if (!isHungarianVowel(cps[i - 1].value) || !isHungarianVowel(cps[i + rule.length].value)) continue;

      const size_t split = i + 1;
      if (split == 0 || split >= cps.size()) continue;
      // Secondary readability guard: both rendered word parts must contain a vowel.
      if (isHungarianCompoundBoundary(cps, split) || isInsideHungarianCompoundLeft(cps, split)) continue;
      if (!hasHungarianVowel(cps, 0, split) || !hasHungarianVowel(cps, split, cps.size())) continue;
      outBreaks.push_back({byteOffsetForIndex(cps, split), true, rule.replacement});
    }
  }
}

void sortAndDedupeBreakInfos(std::vector<Hyphenator::BreakInfo>& infos) {
  std::sort(infos.begin(), infos.end(), [](const Hyphenator::BreakInfo& a, const Hyphenator::BreakInfo& b) {
    if (a.byteOffset != b.byteOffset) {
      return a.byteOffset < b.byteOffset;
    }
    if (a.replacement != b.replacement) return a.replacement > b.replacement;
    return a.requiresInsertedHyphen < b.requiresInsertedHyphen;
  });

  infos.erase(std::unique(infos.begin(), infos.end(),
                          [](const Hyphenator::BreakInfo& a, const Hyphenator::BreakInfo& b) {
                            return a.byteOffset == b.byteOffset;
                          }),
              infos.end());
}

}  // namespace

std::vector<Hyphenator::BreakInfo> Hyphenator::breakOffsets(const std::string& word, const bool includeFallback) {
  if (word.empty()) {
    return {};
  }

  // Convert to codepoints and normalize word boundaries.
  auto cps = collectCodepoints(word);
  trimSurroundingPunctuationAndFootnote(cps);
  const auto* hyphenator = cachedHyphenator_;
  const bool useHungarianExtended = hungarianExtended_ && preferredLanguageIsHungarian_;

  // Detect apostrophe-like separators early; used by both branches below.
  bool hasApostropheLikeSeparator = false;
  for (const auto& cp : cps) {
    if (isApostrophe(cp.value)) {
      hasApostropheLikeSeparator = true;
      break;
    }
  }

  // Explicit hyphen markers (soft or hard) take precedence over language breaks.
  auto explicitBreakInfos = buildExplicitBreakInfos(cps);
  if (!explicitBreakInfos.empty()) {
    // When a word contains explicit hyphens we also run Liang patterns on each alphabetic
    // segment between them. Without this, "US-Satellitensystems" would only offer one split
    // point (after "US-"), making it impossible to break mid-"Satellitensystems" even when
    // "US-Satelliten-" would fit on the line.
    //
    // Example: "US-Satellitensystems"
    //   Segments: ["US", "Satellitensystems"]
    //   Explicit break: after "US-"           -> @3  (no inserted hyphen)
    //   Pattern breaks on "Satellitensystems" -> @5  Sa|tel  (+hyphen)
    //                                            @8  Satel|li  (+hyphen)
    //                                            @10 Satelli|ten  (+hyphen)
    //                                            @13 Satelliten|sys  (+hyphen)
    //                                            @16 Satellitensys|tems  (+hyphen)
    //   Result: 6 sorted break points; the line-breaker picks the widest prefix that fits.
    if (hyphenator) {
      appendSegmentPatternBreaks(cps, *hyphenator, /*includeFallback=*/false, explicitBreakInfos);
    }
    // Also add apostrophe contraction breaks when present (e.g. "l'état-major"
    // has both an explicit hyphen and an apostrophe that can independently break).
    if (hasApostropheLikeSeparator) {
      appendApostropheContractionBreaks(cps, explicitBreakInfos);
    }
    if (useHungarianExtended) appendHungarianExtendedBreaks(cps, explicitBreakInfos);
    // Merge all break points into ascending byte-offset order.
    sortAndDedupeBreakInfos(explicitBreakInfos);
    return explicitBreakInfos;
  }

  // Apostrophe-like separators split compounds into alphabetic segments; run Liang on each segment.
  // This allows words like "all'improvviso" to hyphenate within "improvviso" instead of becoming
  // completely unsplittable due to the apostrophe punctuation. Apostrophe contraction breaks are
  // applied regardless of whether a language hyphenator is available.
  if (hasApostropheLikeSeparator) {
    std::vector<BreakInfo> segmentedBreaks;
    if (hyphenator) {
      appendSegmentPatternBreaks(cps, *hyphenator, includeFallback, segmentedBreaks);
    }
    appendApostropheContractionBreaks(cps, segmentedBreaks);
    if (useHungarianExtended) appendHungarianExtendedBreaks(cps, segmentedBreaks);
    sortAndDedupeBreakInfos(segmentedBreaks);
    return segmentedBreaks;
  }

  // Ask language hyphenator for legal break points.
  std::vector<size_t> indexes;
  if (hyphenator) {
    indexes = hyphenator->breakIndexes(cps);
  }

  // Only add fallback breaks if needed
  if (includeFallback && indexes.empty()) {
    const size_t minPrefix = hyphenator ? hyphenator->minPrefix() : LiangWordConfig::kDefaultMinPrefix;
    const size_t minSuffix = hyphenator ? hyphenator->minSuffix() : LiangWordConfig::kDefaultMinSuffix;
    for (size_t idx = minPrefix; idx + minSuffix <= cps.size(); ++idx) {
      indexes.push_back(idx);
    }
  }

  std::vector<Hyphenator::BreakInfo> breaks;
  if (preferredLanguageIsHungarian_ && hyphenator) {
    appendHungarianSingleLetterPrefixBreak(cps, *hyphenator, breaks);
    appendHungarianCompoundBoundaryBreaks(cps, breaks);
  }
  if (useHungarianExtended) appendHungarianExtendedBreaks(cps, breaks);
  if (indexes.empty() && breaks.empty()) return {};
  breaks.reserve(breaks.size() + indexes.size());
  for (const size_t idx : indexes) {
    // CJK characters can break without inserting a visible hyphen.
    // Check the codepoint at the break position: if it's a CJK character,
    // no hyphen is needed since CJK scripts don't use hyphenation.
    bool needsHyphen = true;
    if (idx < cps.size() && utf8IsCjkBreakable(cps[idx].value)) {
      needsHyphen = false;
    } else if (idx > 0 && utf8IsCjkBreakable(cps[idx - 1].value)) {
      needsHyphen = false;
    }
    breaks.push_back({byteOffsetForIndex(cps, idx), needsHyphen});
  }

  sortAndDedupeBreakInfos(breaks);
  return breaks;
}

std::vector<Hyphenator::BreakInfo> Hyphenator::breakOffsetsForLanguageExtended(
    const std::string& word, const bool includeFallback, const char* language) {
  // The ordinary EPUB reader uses a global preferred language. Preserve it so
  // reading a Hungarian description never changes subsequent book layout.
  const auto* previous = cachedHyphenator_;
  const bool previousHu = preferredLanguageIsHungarian_;
  const bool previousExtended = hungarianExtended_;
  setPreferredLanguage(language ? language : "hu");
  setHungarianExtended(true);
  auto result = breakOffsets(word, includeFallback);
  cachedHyphenator_ = previous;
  preferredLanguageIsHungarian_ = previousHu;
  hungarianExtended_ = previousExtended;
  return result;
}

std::vector<Hyphenator::BreakInfo> Hyphenator::softHyphenBreakOffsets(const std::string& word) {
  auto cps = collectCodepoints(word);
  std::vector<BreakInfo> out;
  for (size_t i = 1; i + 1 < cps.size(); ++i) {
    if (isSoftHyphen(cps[i].value) && isAlphabetic(cps[i - 1].value) && isAlphabetic(cps[i + 1].value)) {
      out.push_back({cps[i + 1].byteOffset, true});
    }
  }
  return out;
}

void Hyphenator::setPreferredLanguage(const std::string& lang) {
  cachedHyphenator_ = hyphenatorForLanguage(lang);
  preferredLanguageIsHungarian_ = cachedHyphenator_ != nullptr &&
                                  cachedHyphenator_ == getLanguageHyphenatorForPrimaryTag("hu");
}

void Hyphenator::setHungarianExtended(const bool enabled) { hungarianExtended_ = enabled; }

void Hyphenator::setHungarianMinima(const size_t minPrefix, const size_t minSuffix) {
  setHungarianHyphenationMinima(minPrefix, minSuffix);
}
