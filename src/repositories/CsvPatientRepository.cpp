#include "repositories/CsvPatientRepository.h"
#include "utils/CsvUtils.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace {

constexpr std::size_t kExpectedColumns = 6;

std::string trimAscii(const std::string& s) {
    auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
    auto start = std::find_if(s.begin(), s.end(), isNotSpace);
    if (start == s.end()) {
        return "";
    }
    auto end = std::find_if(s.rbegin(), s.rend(), isNotSpace).base();
    return std::string(start, end);
}

std::string normalizeEmail(const std::string& email) {
    std::string trimmed = trimAscii(email);
    for (char& ch : trimmed) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return trimmed;
}

bool isEgyptianMobileOperatorDigit(char c) {
    return c == '0' || c == '1' || c == '2' || c == '5';
}

bool allAsciiDigitsFrom(const std::string& s, std::size_t startPos) {
    for (std::size_t i = startPos; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
    }
    return true;
}

std::string normalizePhone(const std::string& phone) {
    std::string trimmed = trimAscii(phone);
    std::string normalized;
    normalized.reserve(trimmed.size());
    for (unsigned char ch : trimmed) {
        if (std::isspace(ch) || ch == '-' || ch == '(' || ch == ')') {
            continue;
        }
        normalized.push_back(static_cast<char>(ch));
    }

    if (normalized.size() == 13 &&
        normalized.compare(0, 4, "+201") == 0 &&
        isEgyptianMobileOperatorDigit(normalized[4]) &&
        allAsciiDigitsFrom(normalized, 5)) {
        return "0" + normalized.substr(3);
    }
    if (normalized.size() == 14 &&
        normalized.compare(0, 5, "00201") == 0 &&
        isEgyptianMobileOperatorDigit(normalized[5]) &&
        allAsciiDigitsFrom(normalized, 6)) {
        return "0" + normalized.substr(4);
    }

    return normalized;
}

bool parsePositiveInt(const std::string& raw, int& outValue) {
    std::string trimmed = trimAscii(raw);
    if (trimmed.empty()) {
        return false;
    }
    for (unsigned char ch : trimmed) {
        if (!std::isdigit(ch)) {
            return false;
        }
    }
    try {
        std::size_t pos = 0;
        int parsed = std::stoi(trimmed, &pos);
        if (pos != trimmed.size() || parsed <= 0) {
            return false;
        }
        outValue = parsed;
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    } catch (const std::out_of_range&) {
        return false;
    }
}

bool isHeaderRow(const std::vector<std::string>& row) {
    return row.size() == kExpectedColumns &&
           trimAscii(row[0]) == "userId" &&
           trimAscii(row[1]) == "name" &&
           trimAscii(row[2]) == "email" &&
           trimAscii(row[3]) == "passwordHash" &&
           trimAscii(row[4]) == "phone" &&
           trimAscii(row[5]) == "dateOfBirth";
}

} // namespace

CsvPatientRepository::CsvPatientRepository(std::string filePath)
    : filePath_(std::move(filePath)) {}

std::vector<Patient> CsvPatientRepository::getAll() const {
    std::vector<Patient> patients;
    if (filePath_.empty()) {
        return patients;
    }

    std::ifstream in(filePath_, std::ios::in | std::ios::binary);
    if (!in.is_open()) {
        return patients;
    }

    const auto records = CsvUtils::parseRecords(in);
    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& row = records[i];
        if (i == 0 && isHeaderRow(row)) {
            continue;
        }
        if (row.size() != kExpectedColumns) {
            continue;
        }

        int userId = 0;
        if (!parsePositiveInt(row[0], userId)) {
            continue;
        }

        patients.emplace_back(
            userId,
            row[1],
            row[2],
            row[3],
            row[4],
            row[5]
        );
    }

    return patients;
}

int CsvPatientRepository::nextId() const {
    const auto patients = getAll();
    int maxId = 0;
    for (const auto& patient : patients) {
        if (patient.getUserId() > maxId) {
            maxId = patient.getUserId();
        }
    }
    return maxId + 1;
}

std::optional<Patient> CsvPatientRepository::getById(int userId) const {
    if (userId <= 0) {
        return std::nullopt;
    }
    const auto patients = getAll();
    for (const auto& patient : patients) {
        if (patient.getUserId() == userId) {
            return patient;
        }
    }
    return std::nullopt;
}

std::optional<Patient> CsvPatientRepository::getByEmail(const std::string& email) const {
    const std::string target = normalizeEmail(email);
    if (target.empty()) {
        return std::nullopt;
    }
    const auto patients = getAll();
    for (const auto& patient : patients) {
        if (normalizeEmail(patient.getEmail()) == target) {
            return patient;
        }
    }
    return std::nullopt;
}

std::optional<Patient> CsvPatientRepository::getByPhone(const std::string& phone) const {
    const std::string target = normalizePhone(phone);
    if (target.empty()) {
        return std::nullopt;
    }
    const auto patients = getAll();
    for (const auto& patient : patients) {
        if (normalizePhone(patient.getPhone()) == target) {
            return patient;
        }
    }
    return std::nullopt;
}

bool CsvPatientRepository::add(const Patient& patient) {
    if (patient.getUserId() <= 0 || filePath_.empty()) {
        return false;
    }

    std::filesystem::path targetPath(filePath_);
    std::error_code ec;
    if (std::filesystem::is_directory(targetPath, ec)) {
        return false;
    }

    auto patients = getAll();
    for (const auto& existing : patients) {
        if (existing.getUserId() == patient.getUserId()) {
            return false;
        }
    }

    const std::filesystem::path parentDir = targetPath.parent_path();
    if (!parentDir.empty()) {
        std::filesystem::create_directories(parentDir, ec);
        if (ec) {
            return false;
        }
    }

    const std::filesystem::path tmpPath(filePath_ + ".tmp");
    {
        std::ofstream out(tmpPath, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }

        out << "userId,name,email,passwordHash,phone,dateOfBirth\n";
        auto writePatient = [&out](const Patient& p) {
            out << CsvUtils::formatRow({
                std::to_string(p.getUserId()),
                p.getName(),
                p.getEmail(),
                p.getPasswordHash(),
                p.getPhone(),
                p.getDateOfBirth()
            }) << '\n';
        };

        for (const auto& existing : patients) {
            writePatient(existing);
        }
        writePatient(patient);

        out.flush();
        const bool flushOk = static_cast<bool>(out);
        out.close();
        if (!flushOk || out.fail()) {
            std::error_code removeEc;
            std::filesystem::remove(tmpPath, removeEc);
            return false;
        }
    }

    std::filesystem::rename(tmpPath, targetPath, ec);
    if (ec) {
        std::error_code removeEc;
        std::filesystem::remove(tmpPath, removeEc);
        return false;
    }

    return true;
}
