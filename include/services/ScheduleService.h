#pragma once

#include "models/DoctorSchedule.h"
#include "repositories/IDoctorRepository.h"
#include "repositories/IScheduleRepository.h"

#include <optional>
#include <string>
#include <vector>

class ScheduleService {
public:
    ScheduleService(IScheduleRepository& scheduleRepo, IDoctorRepository& doctorRepo);

    bool addSchedule(
        int doctorId,
        const std::string& dayOfWeek,
        const std::string& startTime,
        const std::string& endTime,
        int maxPatients,
        bool isOff,
        std::string& errorMessage
    );

    bool updateSchedule(
        int scheduleId,
        const std::string& dayOfWeek,
        const std::string& startTime,
        const std::string& endTime,
        int maxPatients,
        bool isOff,
        std::string& errorMessage
    );

    bool updateCapacity(int scheduleId, int maxPatients, std::string& errorMessage);
    bool setDayOff(int scheduleId, bool isOff, std::string& errorMessage);
    bool deleteSchedule(int scheduleId, std::string& errorMessage);

    std::optional<DoctorSchedule> getScheduleById(int scheduleId) const;
    std::vector<DoctorSchedule> getSchedulesByDoctor(int doctorId) const;
    std::vector<DoctorSchedule> getAllSchedules() const;

    static std::string canonicalizeDay(const std::string& raw);
    static int daySortOrder(const std::string& canonicalDay);

private:
    IScheduleRepository& scheduleRepo_;
    IDoctorRepository& doctorRepo_;
};
