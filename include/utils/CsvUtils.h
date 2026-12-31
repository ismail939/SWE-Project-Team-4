#pragma once
#include <istream>
#include <string>
#include <vector>

namespace CsvUtils {

std::string escapeField(const std::string& field);
std::string formatRow(const std::vector<std::string>& fields);
std::vector<std::vector<std::string>> parseRecords(std::istream& in);

} // namespace CsvUtils
