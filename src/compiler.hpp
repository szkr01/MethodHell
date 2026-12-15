#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace mh {
std::string compile(const std::filesystem::path& path, const std::vector<std::filesystem::path>& search = {});
}
