#pragma once

#include "models/DoctorSchedule.h"
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <vector>

class IScheduleRepository {
public:
    virtual ~IScheduleRepository() = default;

    virtual bool add(const DoctorSchedule& schedule) = 0;
    virtual bool update(const DoctorSchedule& schedule) = 0;
    // Named `remove` because `delete` is a reserved keyword in C++.
    virtual bool remove(int scheduleId) = 0;

    virtual std::optional<DoctorSchedule> getById(int scheduleId) const = 0;
    virtual std::vector<DoctorSchedule> getAll() const = 0;
    virtual int nextId() const = 0;

    virtual std::vector<DoctorSchedule> getByDoctorId(int doctorId) const {
        std::vector<DoctorSchedule> matches;
        if (doctorId <= 0) return matches;
        for (const auto& schedule : getAll()) {
            if (schedule.getDoctorId() == doctorId) {
                matches.push_back(schedule);
            }
        }
        return matches;
    }

    virtual std::optional<DoctorSchedule> getByDoctorAndDay(
        int doctorId,
        const std::string& dayOfWeek
    ) const {
        if (doctorId <= 0) return std::nullopt;
        auto normalize = [](std::string value) {
            auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
            auto first = std::find_if(value.begin(), value.end(), isNotSpace);
            if (first == value.end()) return std::string{};
            auto last = std::find_if(value.rbegin(), value.rend(), isNotSpace).base();
            std::string trimmed(first, last);
            std::transform(trimmed.begin(), trimmed.end(), trimmed.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            return trimmed;
        };

        const std::string targetDay = normalize(dayOfWeek);
        if (targetDay.empty()) return std::nullopt;
        for (const auto& schedule : getAll()) {
            if (schedule.getDoctorId() == doctorId &&
                normalize(schedule.getDayOfWeek()) == targetDay) {
                return schedule;
            }
        }
        return std::nullopt;
    }
};
