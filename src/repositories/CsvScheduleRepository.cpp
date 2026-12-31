#include "repositories/CsvScheduleRepository.h"
#include "utils/CsvUtils.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

constexpr std::size_t kExpectedColumns = 7;

std::string trim(const std::string& value) {
    auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
    auto first = std::find_if(value.begin(), value.end(), isNotSpace);
    if (first == value.end()) return "";
    auto last = std::find_if(value.rbegin(), value.rend(), isNotSpace).base();
    return std::string(first, last);
}

std::string toLowerTrimmed(const std::string& value) {
    std::string trimmed = trim(value);
    std::transform(trimmed.begin(), trimmed.end(), trimmed.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return trimmed;
}

bool canonicalizeDay(const std::string& raw, std::string& outDay) {
    const std::string lower = toLowerTrimmed(raw);
    static constexpr std::array<const char*, 7> kCanonicalDays = {
        "Sunday", "Monday", "Tuesday", "Wednesday",
        "Thursday", "Friday", "Saturday"
    };
    static constexpr std::array<const char*, 7> kLowerDays = {
        "sunday", "monday", "tuesday", "wednesday",
        "thursday", "friday", "saturday"
    };
    for (std::size_t i = 0; i < kLowerDays.size(); ++i) {
        if (lower == kLowerDays[i]) {
            outDay = kCanonicalDays[i];
            return true;
        }
    }
    return false;
}

bool parseNonNegativeInt(const std::string& raw, int& outValue) {
    const std::string value = trim(raw);
    if (value.empty()) return false;
    for (unsigned char ch : value) {
        if (!std::isdigit(ch)) return false;
    }
    try {
        std::size_t pos = 0;
        const int parsed = std::stoi(value, &pos);
        if (pos != value.size() || parsed < 0) return false;
        outValue = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parsePositiveInt(const std::string& raw, int& outValue) {
    int parsed = 0;
    if (!parseNonNegativeInt(raw, parsed) || parsed <= 0) return false;
    outValue = parsed;
    return true;
}

bool parseBool(const std::string& raw, bool& outValue) {
    const std::string value = toLowerTrimmed(raw);
    if (value == "true" || value == "1") {
        outValue = true;
        return true;
    }
    if (value == "false" || value == "0") {
        outValue = false;
        return true;
    }
    return false;
}

bool parseTimeOfDay(const std::string& raw, int& outMinutes, std::string& outNormalized) {
    const std::string value = trim(raw);
    if (value.size() != 5 || value[2] != ':') return false;
    static constexpr std::array<std::size_t, 4> kDigitIndices = {0, 1, 3, 4};
    for (std::size_t i : kDigitIndices) {
        if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
    }
    const int hour = (value[0] - '0') * 10 + (value[1] - '0');
    const int minute = (value[3] - '0') * 10 + (value[4] - '0');
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return false;
    outMinutes = hour * 60 + minute;
    outNormalized = value;
    return true;
}

bool validateAndNormalize(const DoctorSchedule& input, DoctorSchedule& outNormalized) {
    if (input.getScheduleId() <= 0 || input.getDoctorId() <= 0) {
        return false;
    }

    std::string canonicalDay;
    if (!canonicalizeDay(input.getDayOfWeek(), canonicalDay)) {
        return false;
    }

    const std::string rawStart = trim(input.getStartTime());
    const std::string rawEnd = trim(input.getEndTime());
    std::string normStart;
    std::string normEnd;

    if (input.isOff()) {
        if (input.getMaxPatients() < 0) {
            return false;
        }
        if (!rawStart.empty() || !rawEnd.empty()) {
            int startMin = 0;
            int endMin = 0;
            if (!parseTimeOfDay(rawStart, startMin, normStart) ||
                !parseTimeOfDay(rawEnd, endMin, normEnd) ||
                startMin >= endMin) {
                return false;
            }
        }
    } else {
        if (input.getMaxPatients() <= 0) {
            return false;
        }
        int startMin = 0;
        int endMin = 0;
        if (!parseTimeOfDay(rawStart, startMin, normStart) ||
            !parseTimeOfDay(rawEnd, endMin, normEnd) ||
            startMin >= endMin) {
            return false;
        }
    }

    outNormalized = DoctorSchedule(
        input.getScheduleId(),
        input.getDoctorId(),
        std::move(canonicalDay),
        std::move(normStart),
        std::move(normEnd),
        input.getMaxPatients(),
        input.isOff()
    );
    return true;
}

bool isHeaderRow(const std::vector<std::string>& row) {
    return row.size() == kExpectedColumns &&
           trim(row[0]) == "scheduleId" &&
           trim(row[1]) == "doctorId" &&
           trim(row[2]) == "dayOfWeek" &&
           trim(row[3]) == "startTime" &&
           trim(row[4]) == "endTime" &&
           trim(row[5]) == "maxPatients" &&
           trim(row[6]) == "isOff";
}

bool saveAll(const std::string& filePath, const std::vector<DoctorSchedule>& schedules) {
    if (filePath.empty()) return false;

    std::filesystem::path targetPath(filePath);
    std::error_code ec;
    if (std::filesystem::is_directory(targetPath, ec)) return false;

    const std::filesystem::path parentDir = targetPath.parent_path();
    if (!parentDir.empty()) {
        std::filesystem::create_directories(parentDir, ec);
        if (ec) return false;
    }

    const std::filesystem::path tempPath(filePath + ".tmp");
    {
        std::ofstream out(tempPath, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;

        out << "scheduleId,doctorId,dayOfWeek,startTime,endTime,maxPatients,isOff\n";
        for (const auto& schedule : schedules) {
            out << CsvUtils::formatRow({
                std::to_string(schedule.getScheduleId()),
                std::to_string(schedule.getDoctorId()),
                schedule.getDayOfWeek(),
                schedule.getStartTime(),
                schedule.getEndTime(),
                std::to_string(schedule.getMaxPatients()),
                schedule.isOff() ? "true" : "false"
            }) << '\n';
        }

        out.flush();
        const bool flushOk = static_cast<bool>(out);
        out.close();
        if (!flushOk || out.fail()) {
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

} // namespace

CsvScheduleRepository::CsvScheduleRepository(std::string filePath)
    : filePath_(std::move(filePath)) {}

std::vector<DoctorSchedule> CsvScheduleRepository::getAll() const {
    std::vector<DoctorSchedule> schedules;
    if (filePath_.empty()) return schedules;

    std::error_code ec;
    if (std::filesystem::is_directory(filePath_, ec)) return schedules;

    std::ifstream in(filePath_, std::ios::in | std::ios::binary);
    if (!in.is_open()) return schedules;

    const auto records = CsvUtils::parseRecords(in);
    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& row = records[i];
        if (i == 0 && isHeaderRow(row)) {
            continue;
        }
        if (row.size() != kExpectedColumns) {
            continue;
        }

        int scheduleId = 0;
        int doctorId = 0;
        int maxPatients = 0;
        bool isOff = false;
        if (!parsePositiveInt(row[0], scheduleId)) continue;
        if (!parsePositiveInt(row[1], doctorId)) continue;
        if (!parseNonNegativeInt(row[5], maxPatients)) continue;
        if (!parseBool(row[6], isOff)) continue;

        DoctorSchedule candidate(scheduleId, doctorId, row[2], row[3], row[4], maxPatients, isOff);
        DoctorSchedule normalized;
        if (!validateAndNormalize(candidate, normalized)) {
            continue;
        }
        schedules.push_back(std::move(normalized));
    }
    return schedules;
}

std::optional<DoctorSchedule> CsvScheduleRepository::getById(int scheduleId) const {
    if (scheduleId <= 0) return std::nullopt;
    for (const auto& schedule : getAll()) {
        if (schedule.getScheduleId() == scheduleId) {
            return schedule;
        }
    }
    return std::nullopt;
}

int CsvScheduleRepository::nextId() const {
    int maxId = 0;
    for (const auto& schedule : getAll()) {
        maxId = std::max(maxId, schedule.getScheduleId());
    }
    return maxId + 1;
}

bool CsvScheduleRepository::add(const DoctorSchedule& schedule) {
    if (filePath_.empty()) return false;

    DoctorSchedule normalized;
    if (!validateAndNormalize(schedule, normalized)) {
        return false;
    }

    auto schedules = getAll();
    const std::string targetDay = toLowerTrimmed(normalized.getDayOfWeek());
    for (const auto& existing : schedules) {
        if (existing.getScheduleId() == normalized.getScheduleId()) {
            return false;
        }
        if (existing.getDoctorId() == normalized.getDoctorId() &&
            toLowerTrimmed(existing.getDayOfWeek()) == targetDay) {
            return false;
        }
    }

    schedules.push_back(std::move(normalized));
    return saveAll(filePath_, schedules);
}

bool CsvScheduleRepository::update(const DoctorSchedule& schedule) {
    if (filePath_.empty()) return false;

    DoctorSchedule normalized;
    if (!validateAndNormalize(schedule, normalized)) {
        return false;
    }

    auto schedules = getAll();
    const std::string targetDay = toLowerTrimmed(normalized.getDayOfWeek());
    std::size_t matchIndex = schedules.size();
    for (std::size_t i = 0; i < schedules.size(); ++i) {
        if (schedules[i].getScheduleId() == normalized.getScheduleId()) {
            matchIndex = i;
        } else if (schedules[i].getDoctorId() == normalized.getDoctorId() &&
                   toLowerTrimmed(schedules[i].getDayOfWeek()) == targetDay) {
            return false;
        }
    }

    if (matchIndex == schedules.size()) {
        return false;
    }

    schedules[matchIndex] = std::move(normalized);
    return saveAll(filePath_, schedules);
}

bool CsvScheduleRepository::remove(int scheduleId) {
    if (scheduleId <= 0 || filePath_.empty()) return false;

    auto schedules = getAll();
    const auto originalSize = schedules.size();
    schedules.erase(
        std::remove_if(schedules.begin(), schedules.end(),
                       [scheduleId](const DoctorSchedule& s) {
                           return s.getScheduleId() == scheduleId;
                       }),
        schedules.end()
    );
    if (schedules.size() == originalSize) {
        return false;
    }
    return saveAll(filePath_, schedules);
}
