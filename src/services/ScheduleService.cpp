#include "services/ScheduleService.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <utility>

namespace {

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

bool validateFields(
    const std::string& dayOfWeek,
    const std::string& startTime,
    const std::string& endTime,
    int maxPatients,
    bool isOff,
    std::string& outCanonicalDay,
    std::string& outStart,
    std::string& outEnd,
    std::string& errorMessage
) {
    outCanonicalDay = ScheduleService::canonicalizeDay(dayOfWeek);
    if (outCanonicalDay.empty()) {
        errorMessage = "Invalid day of week. Use Sunday through Saturday.";
        return false;
    }

    const std::string rawStart = trim(startTime);
    const std::string rawEnd = trim(endTime);
    outStart.clear();
    outEnd.clear();

    if (isOff) {
        if (maxPatients < 0) {
            errorMessage = "Max patients cannot be negative.";
            return false;
        }
        if (rawStart.empty() != rawEnd.empty()) {
            errorMessage = "For an off day, provide both start and end times or leave both empty.";
            return false;
        }
        if (!rawStart.empty()) {
            int startMin = 0;
            int endMin = 0;
            if (!parseTimeOfDay(rawStart, startMin, outStart) ||
                !parseTimeOfDay(rawEnd, endMin, outEnd)) {
                errorMessage = "Time must be in 24-hour HH:MM format (e.g., 09:00).";
                return false;
            }
            if (startMin >= endMin) {
                errorMessage = "End time must be after start time.";
                return false;
            }
        }
    } else {
        if (maxPatients <= 0) {
            errorMessage = "Max patients must be greater than 0 for a working day.";
            return false;
        }
        int startMin = 0;
        int endMin = 0;
        if (!parseTimeOfDay(rawStart, startMin, outStart) ||
            !parseTimeOfDay(rawEnd, endMin, outEnd)) {
            errorMessage = "Time must be in 24-hour HH:MM format (e.g., 09:00).";
            return false;
        }
        if (startMin >= endMin) {
            errorMessage = "End time must be after start time.";
            return false;
        }
    }

    errorMessage.clear();
    return true;
}

} // namespace

ScheduleService::ScheduleService(
    IScheduleRepository& scheduleRepo,
    IDoctorRepository& doctorRepo
)
    : scheduleRepo_(scheduleRepo), doctorRepo_(doctorRepo) {}

std::string ScheduleService::canonicalizeDay(const std::string& raw) {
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
            return kCanonicalDays[i];
        }
    }
    return "";
}

int ScheduleService::daySortOrder(const std::string& canonicalDay) {
    const std::string lower = toLowerTrimmed(canonicalDay);
    static constexpr std::array<const char*, 7> kLowerDays = {
        "sunday", "monday", "tuesday", "wednesday",
        "thursday", "friday", "saturday"
    };
    for (std::size_t i = 0; i < kLowerDays.size(); ++i) {
        if (lower == kLowerDays[i]) {
            return static_cast<int>(i);
        }
    }
    return 7;
}

bool ScheduleService::addSchedule(
    int doctorId,
    const std::string& dayOfWeek,
    const std::string& startTime,
    const std::string& endTime,
    int maxPatients,
    bool isOff,
    std::string& errorMessage
) {
    if (doctorId <= 0 || !doctorRepo_.getById(doctorId).has_value()) {
        errorMessage = "Doctor not found.";
        return false;
    }

    std::string canonicalDay;
    std::string normStart;
    std::string normEnd;
    if (!validateFields(dayOfWeek, startTime, endTime, maxPatients, isOff,
                        canonicalDay, normStart, normEnd, errorMessage)) {
        return false;
    }

    if (scheduleRepo_.getByDoctorAndDay(doctorId, canonicalDay).has_value()) {
        errorMessage = "A schedule for " + canonicalDay + " already exists for this doctor.";
        return false;
    }

    DoctorSchedule schedule(
        scheduleRepo_.nextId(),
        doctorId,
        std::move(canonicalDay),
        std::move(normStart),
        std::move(normEnd),
        maxPatients,
        isOff
    );
    if (!scheduleRepo_.add(schedule)) {
        errorMessage = "Failed to save schedule.";
        return false;
    }

    errorMessage.clear();
    return true;
}

bool ScheduleService::updateSchedule(
    int scheduleId,
    const std::string& dayOfWeek,
    const std::string& startTime,
    const std::string& endTime,
    int maxPatients,
    bool isOff,
    std::string& errorMessage
) {
    auto existing = scheduleRepo_.getById(scheduleId);
    if (!existing.has_value()) {
        errorMessage = "Schedule not found.";
        return false;
    }

    std::string canonicalDay;
    std::string normStart;
    std::string normEnd;
    if (!validateFields(dayOfWeek, startTime, endTime, maxPatients, isOff,
                        canonicalDay, normStart, normEnd, errorMessage)) {
        return false;
    }

    auto conflict = scheduleRepo_.getByDoctorAndDay(existing->getDoctorId(), canonicalDay);
    if (conflict.has_value() && conflict->getScheduleId() != scheduleId) {
        errorMessage = "Another schedule for " + canonicalDay + " already exists for this doctor.";
        return false;
    }

    DoctorSchedule updated(
        scheduleId,
        existing->getDoctorId(),
        std::move(canonicalDay),
        std::move(normStart),
        std::move(normEnd),
        maxPatients,
        isOff
    );
    if (!scheduleRepo_.update(updated)) {
        errorMessage = "Failed to update schedule.";
        return false;
    }

    errorMessage.clear();
    return true;
}

bool ScheduleService::updateCapacity(
    int scheduleId,
    int maxPatients,
    std::string& errorMessage
) {
    auto existing = scheduleRepo_.getById(scheduleId);
    if (!existing.has_value()) {
        errorMessage = "Schedule not found.";
        return false;
    }

    if (existing->isOff()) {
        if (maxPatients < 0) {
            errorMessage = "Max patients cannot be negative.";
            return false;
        }
    } else {
        if (maxPatients <= 0) {
            errorMessage = "Max patients must be greater than 0 for a working day.";
            return false;
        }
    }

    existing->setMaxPatients(maxPatients);
    if (!scheduleRepo_.update(*existing)) {
        errorMessage = "Failed to update capacity.";
        return false;
    }

    errorMessage.clear();
    return true;
}

bool ScheduleService::setDayOff(
    int scheduleId,
    bool isOff,
    std::string& errorMessage
) {
    auto existing = scheduleRepo_.getById(scheduleId);
    if (!existing.has_value()) {
        errorMessage = "Schedule not found.";
        return false;
    }

    if (existing->isOff() == isOff) {
        errorMessage = isOff
            ? "This day is already marked as Off."
            : "This day is already marked as Working.";
        return false;
    }

    if (!isOff) {
        if (trim(existing->getStartTime()).empty() || trim(existing->getEndTime()).empty()) {
            errorMessage = "Cannot mark as Working without valid start and end hours. Use 'Edit schedule day' to set hours and capacity.";
            return false;
        }
        if (existing->getMaxPatients() <= 0) {
            errorMessage = "Cannot mark as Working when max patients is 0. Use 'Edit schedule day' or 'Update daily capacity' first.";
            return false;
        }
    }

    existing->setOff(isOff);
    if (!scheduleRepo_.update(*existing)) {
        errorMessage = "Failed to update day status.";
        return false;
    }

    errorMessage.clear();
    return true;
}

bool ScheduleService::deleteSchedule(int scheduleId, std::string& errorMessage) {
    if (scheduleId <= 0 || !scheduleRepo_.getById(scheduleId).has_value()) {
        errorMessage = "Schedule not found.";
        return false;
    }
    if (!scheduleRepo_.remove(scheduleId)) {
        errorMessage = "Failed to delete schedule.";
        return false;
    }
    errorMessage.clear();
    return true;
}

std::optional<DoctorSchedule> ScheduleService::getScheduleById(int scheduleId) const {
    return scheduleRepo_.getById(scheduleId);
}

std::vector<DoctorSchedule> ScheduleService::getSchedulesByDoctor(int doctorId) const {
    auto schedules = scheduleRepo_.getByDoctorId(doctorId);
    std::sort(schedules.begin(), schedules.end(),
              [](const DoctorSchedule& a, const DoctorSchedule& b) {
                  const int dayA = daySortOrder(a.getDayOfWeek());
                  const int dayB = daySortOrder(b.getDayOfWeek());
                  if (dayA != dayB) return dayA < dayB;
                  return a.getScheduleId() < b.getScheduleId();
              });
    return schedules;
}

std::vector<DoctorSchedule> ScheduleService::getAllSchedules() const {
    auto schedules = scheduleRepo_.getAll();
    std::sort(schedules.begin(), schedules.end(),
              [](const DoctorSchedule& a, const DoctorSchedule& b) {
                  if (a.getDoctorId() != b.getDoctorId()) {
                      return a.getDoctorId() < b.getDoctorId();
                  }
                  const int dayA = daySortOrder(a.getDayOfWeek());
                  const int dayB = daySortOrder(b.getDayOfWeek());
                  if (dayA != dayB) return dayA < dayB;
                  return a.getScheduleId() < b.getScheduleId();
              });
    return schedules;
}
