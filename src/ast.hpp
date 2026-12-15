#pragma once
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mh {
struct Loc { std::string file; int line = 1, col = 1; };
struct Error : std::runtime_error {
    Error(const Loc& loc, const std::string& text)
        : std::runtime_error(loc.file + ":" + std::to_string(loc.line) + ":" + std::to_string(loc.col) + ": " + text) {}
};
enum class Kind { Id, Integer, Float, String, Boolean, Array, Lambda, Call };
struct Pattern { Loc loc; std::string name; std::vector<Pattern> parts; bool list = false; };
struct Expr;
using E = std::shared_ptr<Expr>;
struct Expr {
    Kind kind; Loc loc; std::string text; E receiver;
    std::vector<E> args; std::vector<Pattern> patterns;
    E body;
};
E parse(std::string_view source, const std::string& name);
std::string read_file(const std::string& name);
}
