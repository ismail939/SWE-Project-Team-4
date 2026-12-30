#pragma once
#include <algorithm>
#include <cctype>
#include <iostream>
#include <optional>
#include <string>

namespace InputUtils {

inline std::string trim(const std::string& s) {
    auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
    auto start = std::find_if(s.begin(), s.end(), isNotSpace);
    if (start == s.end()) return "";
    auto end = std::find_if(s.rbegin(), s.rend(), isNotSpace).base();
    return std::string(start, end);
}

inline std::optional<std::string> readLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) {
        return std::nullopt; // EOF
    }
    return trim(line);
}

inline std::optional<int> readMenuChoice(const std::string& prompt, int minVal, int maxVal) {
    while (true) {
        auto line = readLine(prompt);
        if (!line.has_value()) {
            return std::nullopt;
        }
        if (line->empty()) {
            std::cout << "Please enter a number between "
                      << minVal << " and " << maxVal << ".\n";
            continue;
        }
        bool allDigits = std::all_of(line->begin(), line->end(),
            [](unsigned char ch) { return std::isdigit(ch); });
        if (!allDigits) {
            std::cout << "Invalid input. Enter a number ("
                      << minVal << "-" << maxVal << ").\n";
            continue;
        }
        try {
            int val = std::stoi(*line);
            if (val >= minVal && val <= maxVal) {
                return val;
            }
        } catch (...) {
            // Overflow falls through to the message below.
        }
        std::cout << "Choice out of range ("
                  << minVal << "-" << maxVal << ").\n";
    }
}

} 