#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

using I64 = std::int64_t;
namespace fs = std::filesystem;
constexpr I64 step = 900000; // 15 minutes in milliseconds
struct Bar { I64 time; double open, close; };
struct Config { std::size_t fast=5, slow=20; double cash=10000, fee=10, slip=2; };
[[noreturn]] void error(std::string msg);
I64 integer(std::string_view s);
double number(const std::string& s);
std::vector<Bar> read_bars(const fs::path& path);
void run(const std::vector<Bar>& bars, const Config& cfg, const fs::path& out);
