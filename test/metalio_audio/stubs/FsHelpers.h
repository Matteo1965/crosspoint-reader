#pragma once
#include <string>
#include <string_view>
namespace FsHelpers {
bool naturalLess(const std::string&, const std::string&);
bool checkFileExtension(std::string_view, const char*);
}
