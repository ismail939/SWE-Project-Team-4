#include "repositories/CsvSpecialityRepository.h"
#include "utils/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

namespace {

constexpr std::size_t kLegacyColumns = 3;
constexpr std::size_t kExpectedColumns = 4;

std::string trim(const std::string& value) {
    auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
    auto first = std::find_if(value.begin(), value.end(), isNotSpace);
    if (first == value.end()) return "";
    auto last = std::find_if(value.rbegin(), value.rend(), isNotSpace).base();
    return std::string(first, last);
}

bool parsePositiveInt(const std::string& raw, int& outId) {
    const std::string value = trim(raw);
    if (value.empty()) return false;
    for (unsigned char ch : value) {
        if (!std::isdigit(ch)) return false;
    }
    try {
        std::size_t pos = 0;
        int parsed = std::stoi(value, &pos);
        if (pos != value.size() || parsed <= 0) return false;
        outId = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseActive(const std::string& raw, bool& outActive) {
    std::string value = trim(raw);
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (value == "true" || value == "1") {
        outActive = true;
        return true;
    }
    if (value == "false" || value == "0") {
        outActive = false;
        return true;
    }
    return false;
}

} // namespace

CsvSpecialityRepository::CsvSpecialityRepository(std::string filePath)
    : filePath_(std::move(filePath)) {}

std::vector<Speciality> CsvSpecialityRepository::getAll() const {
    std::vector<Speciality> result;
    if (filePath_.empty()) return result;

    std::error_code ec;
    if (std::filesystem::is_directory(filePath_, ec)) return result;

    std::ifstream file(filePath_, std::ios::in | std::ios::binary);
    if (!file.is_open()) return result;

    const auto rows = CsvUtils::parseRecords(file);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        if (i == 0 && (row.size() == kLegacyColumns || row.size() == kExpectedColumns) &&
            trim(row[0]) == "Id") {
            continue;
        }
        if (row.size() != kLegacyColumns && row.size() != kExpectedColumns) continue;

        int id = 0;
        bool active = false;
        if (!parsePositiveInt(row[0], id)) continue;
        if (trim(row[1]).empty()) continue;
        if (!parseActive(row[2], active)) continue;

        const std::string description = (row.size() == kExpectedColumns) ? row[3] : "";
        result.emplace_back(id, row[1], active, description);
    }
    return result;
}

std::optional<Speciality> CsvSpecialityRepository::getById(int id) const {
    if (id <= 0) return std::nullopt;
    for (const auto& s : getAll()) {
        if (s.getId() == id) return s;
    }
    return std::nullopt;
}

int CsvSpecialityRepository::nextId() const {
    int maxId = 0;
    for (const auto& s : getAll()) {
        if (s.getId() > maxId) maxId = s.getId();
    }
    return maxId + 1;
}

bool CsvSpecialityRepository::add(const Speciality& speciality) {
    if (speciality.getId() <= 0 || trim(speciality.getName()).empty()) {
        return false;
    }
    auto all = getAll();
    for (const auto& existing : all) {
        if (existing.getId() == speciality.getId()) {
            return false;
        }
    }
    all.push_back(speciality);
    return saveAll(all);
}

bool CsvSpecialityRepository::update(const Speciality& speciality) {
    if (speciality.getId() <= 0 || trim(speciality.getName()).empty()) {
        return false;
    }
    auto all = getAll();
    bool found = false;
    for (auto& s : all) {
        if (s.getId() == speciality.getId()) {
            s = speciality;
            found = true;
            break;
        }
    }
    return found && saveAll(all);
}

bool CsvSpecialityRepository::saveAll(const std::vector<Speciality>& items) const {
    if (filePath_.empty()) return false;

    std::filesystem::path targetPath(filePath_);
    std::error_code ec;
    if (std::filesystem::is_directory(targetPath, ec)) {
        return false;
    }

    const std::filesystem::path parentDir = targetPath.parent_path();
    if (!parentDir.empty()) {
        std::filesystem::create_directories(parentDir, ec);
        if (ec) return false;
    }

    const std::filesystem::path tempPath(filePath_ + ".tmp");
    {
        std::ofstream file(tempPath, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!file.is_open()) return false;

        file << "Id,Name,IsActive,Description\n";
        for (const auto& s : items) {
            file << CsvUtils::formatRow({
                std::to_string(s.getId()),
                s.getName(),
                s.isActive() ? "true" : "false",
                s.getDescription()
            }) << '\n';
        }

        file.flush();
        const bool flushOk = static_cast<bool>(file);
        file.close();
        if (!flushOk || file.fail()) {
            std::error_code removeEc;
            std::filesystem::remove(tempPath, removeEc);
            return false;
        }
    }

    std::filesystem::rename(tempPath, targetPath, ec);
    if (ec) {
        std::error_code removeEc;
        std::filesystem::remove(tempPath, removeEc);
        return false;
    }
    return true;
}