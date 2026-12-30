#pragma once

#include <expected>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace test {
    inline std::string ResourcePath(std::string_view name) {
        return "tests/resources/" + std::string(name);
    }

    inline std::expected<std::string, std::string> ReadResource(std::string_view name) {
        const auto path = ResourcePath(name);
        std::ifstream input(path, std::ios::binary);
        if (!input)
            return std::unexpected("Cannot open test resource: " + path);
        std::string source{ std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
        if (input.bad())
            return std::unexpected("Cannot read test resource: " + path);
        return source;
    }
}  // namespace test
