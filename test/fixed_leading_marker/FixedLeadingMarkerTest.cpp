#include "../../lib/Epub/Epub/FixedLeadingMarker.h"
#include <cassert>
#include <initializer_list>
#include <string_view>

static bool marker(std::initializer_list<std::string_view> tokens) {
  return FixedLeadingMarker::boundary(tokens.size(), [&](size_t i) { return tokens.begin()[i]; });
}
int main() {
  assert(marker({"–"}) && marker({"—"}) && marker({"-"}) && marker({"•"}));
  assert(marker({"1."}) && marker({"12)"}) && marker({"123.)"}));
  assert(marker({"a)"}) && marker({"A.)"}));
  assert(marker({"12", "."}) && marker({"12", ")"}) && marker({"12", ".)"}));
  assert(marker({"A", ")"}) && marker({"A", ".)"}));
  assert(marker({"A", ".", ")"}) && marker({"12", ".", ")"}) && marker({"12.", ")"}));
  assert(!marker({"12"}) && !marker({"A."}) && !marker({"A", "."}));
  assert(!marker({"12.5"}) && !marker({"word"}) && !marker({"–word"}));
  assert(!marker({"–", "word"}) && !marker({"A", "word"}));
  assert(FixedLeadingMarker::extendsMarker("12.", ")"));
  assert(!FixedLeadingMarker::extendsMarker("12.", "5"));
}
