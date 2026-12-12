#pragma once

#include <cstddef>
#include <string_view>

// CPHUN-224 marker grammar, independent of the paragraph's token storage.
namespace FixedLeadingMarker {
inline bool dash(std::string_view token) { return token == "–" || token == "—"; }
inline bool digits(std::string_view token) {
  if (token.empty()) return false;
  for (const char c : token) if (c < '0' || c > '9') return false;
  return true;
}
inline bool alpha(std::string_view token) {
  return token.size() == 1 &&
         ((token[0] >= 'a' && token[0] <= 'z') || (token[0] >= 'A' && token[0] <= 'Z'));
}
inline bool complete(std::string_view token) {
  if (dash(token) || token == "•" || token == "-") return true;
  if (token.size() < 2) return false;
  size_t end = 0;
  while (end < token.size() && token[end] >= '0' && token[end] <= '9') ++end;
  if (end != 0) {
    const auto suffix = token.substr(end);
    return suffix == "." || suffix == ")" || suffix == ".)";
  }
  if (!alpha(token.substr(0, 1))) return false;
  const auto suffix = token.substr(1);
  return suffix == ")" || suffix == ".)";
}
template <typename GetToken>
bool boundary(size_t count, GetToken at) {
  if (count == 1) return complete(at(0));
  if (count == 2) {
    const auto leader = at(0), suffix = at(1);
    return (digits(leader) && (suffix == "." || suffix == ")" || suffix == ".)")) ||
           (alpha(leader) && (suffix == ")" || suffix == ".)")) ||
           (complete(leader) && leader.back() == '.' && suffix == ")");
  }
  return count == 3 && at(1) == "." && at(2) == ")" &&
         (digits(at(0)) || alpha(at(0)));
}
inline bool extendsMarker(std::string_view previous, std::string_view next) {
  return next == ")" && !previous.empty() && previous.back() == '.';
}
}  // namespace FixedLeadingMarker
