#pragma once

#include "models/DoctorSchedule.h"
#include "repositories/IDoctorRepository.h"
#include "repositories/IScheduleRepository.h"
#include "repositories/ISpecialityRepository.h"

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

class DoctorDiscoveryService {
public:
    DoctorDiscoveryService(
        ISpecialityRepository& specialityRepo,
        IDoctorRepository& doctorRepo,
        IScheduleRepository* scheduleRepo = nullptr
    );

    std::vector<SpecialitySummary> getAvailableSpecialities() const;
    std::optional<SpecialitySummary> getSpecialityById(int specialityId) const;
    std::vector<DoctorListing> getDoctorsBySpecialityId(int specialityId) const;
    std::vector<DoctorListing> getDoctorsBySpecialityName(const std::string& specialityName) const;

    static std::string formatAvailability(const std::vector<DoctorSchedule>& schedules);
    static std::string formatRating(double rating, int reviewCount);

private:
    ISpecialityRepository& specialityRepo_;
    IDoctorRepository& doctorRepo_;
    IScheduleRepository* scheduleRepo_;
};
