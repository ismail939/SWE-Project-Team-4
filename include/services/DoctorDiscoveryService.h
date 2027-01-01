#pragma once

#include "models/DoctorSchedule.h"
#include "repositories/IDoctorRepository.h"
#include "repositories/IScheduleRepository.h"
#include "repositories/ISpecialityRepository.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct SpecialitySummary {
    int id = 0;
    std::string name;
    std::string description;
    int doctorCount = 0;
};

struct DoctorListing {
    int doctorId = 0;
    std::string name;
    std::string speciality;
    double consultationFee = 0.0;
    double rating = 0.0;
    int reviewCount = 0;
    bool isAvailable = false;
    std::vector<DoctorSchedule> workingSchedules;
    std::string availabilitySummary;
};

enum class DayAvailabilityStatus {
    Available,
    Full,
    Off
};

struct WeeklyDaySchedule {
    std::string dayOfWeek;        // Sunday .. Saturday
    bool isConfigured = false;    // True if a row exists in schedule repository
    bool isOff = true;            // True if marked Off or unconfigured
    std::string startTime;        // HH:MM
    std::string endTime;          // HH:MM
    int bookedPatients = 0;       // Active bookings (>= 0)
    int maxPatients = 0;          // Daily max capacity (>= 0)
    int remainingCapacity = 0;    // max(0, maxPatients - bookedPatients) when working
    DayAvailabilityStatus status = DayAvailabilityStatus::Off;
    bool canBook = false;

    std::string formatHours() const;
    std::string formatCapacity() const;
    std::string formatStatus() const;
};

struct DoctorWeeklySchedule {
    int doctorId = 0;
    std::string doctorName;
    std::string speciality;
    double consultationFee = 0.0;
    double rating = 0.0;
    int reviewCount = 0;
    bool scheduleSourceAvailable = false;
    std::vector<WeeklyDaySchedule> days; // 7 entries (Sunday .. Saturday) when source is available
};

class DoctorDiscoveryService {
public:
    using BookedCountProvider = std::function<int(int doctorId, const std::string& dayOfWeek)>;

    DoctorDiscoveryService(
        ISpecialityRepository& specialityRepo,
        IDoctorRepository& doctorRepo,
        IScheduleRepository* scheduleRepo = nullptr,
        BookedCountProvider bookedCountProvider = {}
    );

    std::vector<SpecialitySummary> getAvailableSpecialities() const;
    std::optional<SpecialitySummary> getSpecialityById(int specialityId) const;
    std::vector<DoctorListing> getDoctorsBySpecialityId(int specialityId) const;
    std::vector<DoctorListing> getDoctorsBySpecialityName(const std::string& specialityName) const;

    std::optional<DoctorWeeklySchedule> getDoctorWeeklySchedule(int doctorId) const;
    std::optional<WeeklyDaySchedule> getDoctorDaySchedule(
        int doctorId,
        const std::string& dayOfWeek
    ) const;

    static std::string formatAvailability(const std::vector<DoctorSchedule>& schedules);
    static std::string formatRating(double rating, int reviewCount);

private:
    ISpecialityRepository& specialityRepo_;
    IDoctorRepository& doctorRepo_;
    IScheduleRepository* scheduleRepo_;
    BookedCountProvider bookedCountProvider_;
};