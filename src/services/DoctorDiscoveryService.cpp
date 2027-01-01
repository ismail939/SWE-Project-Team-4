#include "services/DoctorDiscoveryService.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace {

constexpr std::array<const char*, 7> kCanonicalDays = {
    "Sunday", "Monday", "Tuesday", "Wednesday",
    "Thursday", "Friday", "Saturday"
};

constexpr std::array<const char*, 7> kLowerDays = {
    "sunday", "monday", "tuesday", "wednesday",
    "thursday", "friday", "saturday"
};

std::string trim(const std::string& value) {
    auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
    auto first = std::find_if(value.begin(), value.end(), isNotSpace);
    if (first == value.end()) return "";
    auto last = std::find_if(value.rbegin(), value.rend(), isNotSpace).base();
    return std::string(first, last);
}

std::string normalize(const std::string& value) {
    std::string trimmed = trim(value);
    std::transform(trimmed.begin(), trimmed.end(), trimmed.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return trimmed;
}

int daySortOrder(const std::string& day) {
    const std::string lower = normalize(day);
    for (std::size_t i = 0; i < kLowerDays.size(); ++i) {
        if (lower == kLowerDays[i]) {
            return static_cast<int>(i);
        }
    }
    return 7;
}

bool isValidWorkingSchedule(const DoctorSchedule& schedule) {
    return !schedule.isOff() &&
           schedule.getMaxPatients() > 0 &&
           !trim(schedule.getStartTime()).empty() &&
           !trim(schedule.getEndTime()).empty();
}

std::vector<DoctorSchedule> filterAndSortWorkingSchedules(
    const std::vector<DoctorSchedule>& schedules
) {
    std::vector<DoctorSchedule> working;
    for (const auto& schedule : schedules) {
        if (isValidWorkingSchedule(schedule)) {
            working.push_back(schedule);
        }
    }
    std::sort(working.begin(), working.end(),
              [](const DoctorSchedule& a, const DoctorSchedule& b) {
                  const int dayA = daySortOrder(a.getDayOfWeek());
                  const int dayB = daySortOrder(b.getDayOfWeek());
                  if (dayA != dayB) return dayA < dayB;
                  return a.getScheduleId() < b.getScheduleId();
              });
    return working;
}

} // namespace

std::string WeeklyDaySchedule::formatHours() const {
    if (isOff || !isConfigured || trim(startTime).empty() || trim(endTime).empty()) {
        return "-";
    }
    return startTime + "-" + endTime;
}

std::string WeeklyDaySchedule::formatCapacity() const {
    if (isOff || !isConfigured || maxPatients <= 0) {
        return "-";
    }
    return std::to_string(bookedPatients) + "/" + std::to_string(maxPatients);
}

std::string WeeklyDaySchedule::formatStatus() const {
    if (!isConfigured) {
        return "Off (Not scheduled)";
    }
    switch (status) {
        case DayAvailabilityStatus::Available:
            return "Available (" + std::to_string(remainingCapacity) + " left)";
        case DayAvailabilityStatus::Full:
            return "Full";
        case DayAvailabilityStatus::Off:
            return "Off";
    }
    return "Off";
}

DoctorDiscoveryService::DoctorDiscoveryService(
    ISpecialityRepository& specialityRepo,
    IDoctorRepository& doctorRepo,
    IScheduleRepository* scheduleRepo,
    BookedCountProvider bookedCountProvider
)
    : specialityRepo_(specialityRepo),
      doctorRepo_(doctorRepo),
      scheduleRepo_(scheduleRepo),
      bookedCountProvider_(std::move(bookedCountProvider)) {}

std::vector<SpecialitySummary> DoctorDiscoveryService::getAvailableSpecialities() const {
    std::unordered_map<std::string, int> doctorCounts;
    for (const auto& doctor : doctorRepo_.getActive()) {
        const std::string key = normalize(doctor.getSpeciality());
        if (!key.empty()) {
            ++doctorCounts[key];
        }
    }

    std::vector<SpecialitySummary> summaries;
    for (const auto& spec : specialityRepo_.getAll()) {
        if (!spec.isActive()) continue;
        const std::string key = normalize(spec.getName());
        const auto it = doctorCounts.find(key);
        const int count = (it != doctorCounts.end()) ? it->second : 0;
        summaries.push_back(SpecialitySummary{
            spec.getId(),
            spec.getName(),
            spec.getDescription(),
            count
        });
    }

    std::sort(summaries.begin(), summaries.end(),
              [](const SpecialitySummary& a, const SpecialitySummary& b) {
                  return a.id < b.id;
              });
    return summaries;
}

std::optional<SpecialitySummary> DoctorDiscoveryService::getSpecialityById(int specialityId) const {
    if (specialityId <= 0) return std::nullopt;
    const auto spec = specialityRepo_.getById(specialityId);
    if (!spec.has_value() || !spec->isActive()) {
        return std::nullopt;
    }

    const std::string target = normalize(spec->getName());
    int count = 0;
    for (const auto& doctor : doctorRepo_.getActive()) {
        if (normalize(doctor.getSpeciality()) == target) {
            ++count;
        }
    }

    return SpecialitySummary{
        spec->getId(),
        spec->getName(),
        spec->getDescription(),
        count
    };
}

std::vector<DoctorListing> DoctorDiscoveryService::getDoctorsBySpecialityId(int specialityId) const {
    if (specialityId <= 0) return {};
    const auto spec = specialityRepo_.getById(specialityId);
    if (!spec.has_value() || !spec->isActive()) {
        return {};
    }
    return getDoctorsBySpecialityName(spec->getName());
}

std::vector<DoctorListing> DoctorDiscoveryService::getDoctorsBySpecialityName(
    const std::string& specialityName
) const {
    const std::string target = normalize(specialityName);
    if (target.empty()) return {};

    std::unordered_map<int, std::vector<DoctorSchedule>> schedulesByDoctor;
    if (scheduleRepo_ != nullptr) {
        for (const auto& schedule : scheduleRepo_->getAll()) {
            schedulesByDoctor[schedule.getDoctorId()].push_back(schedule);
        }
    }

    std::vector<DoctorListing> listings;
    for (const auto& doctor : doctorRepo_.getActive()) {
        if (normalize(doctor.getSpeciality()) != target) continue;

        DoctorListing listing;
        listing.doctorId = doctor.getDoctorId();
        listing.name = doctor.getName();
        listing.speciality = doctor.getSpeciality();
        listing.consultationFee = doctor.getConsultationFee();
        listing.rating = doctor.getRating();
        listing.reviewCount = doctor.getReviewCount();

        if (scheduleRepo_ == nullptr) {
            listing.isAvailable = false;
            listing.availabilitySummary = "Schedule unavailable";
        } else {
            const auto it = schedulesByDoctor.find(doctor.getDoctorId());
            const std::vector<DoctorSchedule> doctorSchedules =
                (it != schedulesByDoctor.end()) ? it->second : std::vector<DoctorSchedule>{};
            listing.workingSchedules = filterAndSortWorkingSchedules(doctorSchedules);
            listing.isAvailable = !listing.workingSchedules.empty();
            listing.availabilitySummary = formatAvailability(doctorSchedules);
        }

        listings.push_back(std::move(listing));
    }

    std::sort(listings.begin(), listings.end(),
              [](const DoctorListing& a, const DoctorListing& b) {
                  return a.doctorId < b.doctorId;
              });
    return listings;
}

std::optional<DoctorWeeklySchedule> DoctorDiscoveryService::getDoctorWeeklySchedule(
    int doctorId
) const {
    if (doctorId <= 0) return std::nullopt;
    const auto doctor = doctorRepo_.getById(doctorId);
    if (!doctor.has_value() || !doctor->isActive()) {
        return std::nullopt;
    }

    DoctorWeeklySchedule result;
    result.doctorId = doctor->getDoctorId();
    result.doctorName = doctor->getName();
    result.speciality = doctor->getSpeciality();
    result.consultationFee = doctor->getConsultationFee();
    result.rating = doctor->getRating();
    result.reviewCount = doctor->getReviewCount();

    if (scheduleRepo_ == nullptr) {
        result.scheduleSourceAvailable = false;
        return result;
    }

    result.scheduleSourceAvailable = true;
    std::array<std::optional<DoctorSchedule>, 7> schedulesByDay{};
    for (const auto& schedule : scheduleRepo_->getByDoctorId(doctorId)) {
        const int idx = daySortOrder(schedule.getDayOfWeek());
        if (idx < 0 || idx >= 7) continue;
        auto& slot = schedulesByDay[static_cast<std::size_t>(idx)];
        if (!slot.has_value() || schedule.getScheduleId() < slot->getScheduleId()) {
            slot = schedule;
        }
    }

    result.days.reserve(7);
    for (std::size_t i = 0; i < kCanonicalDays.size(); ++i) {
        WeeklyDaySchedule day;
        day.dayOfWeek = kCanonicalDays[i];

        if (schedulesByDay[i].has_value()) {
            const DoctorSchedule& sched = *schedulesByDay[i];
            day.isConfigured = true;
            day.isOff = sched.isOff();
            day.startTime = trim(sched.getStartTime());
            day.endTime = trim(sched.getEndTime());
            day.maxPatients = sched.getMaxPatients();

            if (isValidWorkingSchedule(sched)) {
                int booked = 0;
                if (bookedCountProvider_) {
                    booked = std::max(0, bookedCountProvider_(doctorId, day.dayOfWeek));
                }
                day.bookedPatients = booked;
                if (booked < day.maxPatients) {
                    day.remainingCapacity = day.maxPatients - booked;
                    day.status = DayAvailabilityStatus::Available;
                    day.canBook = true;
                } else {
                    day.remainingCapacity = 0;
                    day.status = DayAvailabilityStatus::Full;
                    day.canBook = false;
                }
            } else {
                // Keep Off days (including toggled-off rows with preserved hours) non-bookable.
                day.isOff = true;
                day.bookedPatients = 0;
                day.remainingCapacity = 0;
                day.status = DayAvailabilityStatus::Off;
                day.canBook = false;
            }
        }

        result.days.push_back(std::move(day));
    }

    return result;
}

std::optional<WeeklyDaySchedule> DoctorDiscoveryService::getDoctorDaySchedule(
    int doctorId,
    const std::string& dayOfWeek
) const {
    const int targetIdx = daySortOrder(dayOfWeek);
    if (targetIdx < 0 || targetIdx >= 7) {
        return std::nullopt;
    }
    const auto weekly = getDoctorWeeklySchedule(doctorId);
    if (!weekly.has_value() || !weekly->scheduleSourceAvailable) {
        return std::nullopt;
    }
    if (static_cast<std::size_t>(targetIdx) >= weekly->days.size()) {
        return std::nullopt;
    }
    return weekly->days[static_cast<std::size_t>(targetIdx)];
}

std::string DoctorDiscoveryService::formatAvailability(
    const std::vector<DoctorSchedule>& schedules
) {
    if (schedules.empty()) {
        return "No schedule set";
    }

    const auto working = filterAndSortWorkingSchedules(schedules);
    if (working.empty()) {
        return "Unavailable (All days off)";
    }

    std::ostringstream oss;
    for (std::size_t i = 0; i < working.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << working[i].getDayOfWeek() << ' '
            << working[i].getStartTime() << '-' << working[i].getEndTime()
            << " (max " << working[i].getMaxPatients() << ')';
    }
    return oss.str();
}

std::string DoctorDiscoveryService::formatRating(double rating, int reviewCount) {
    if (reviewCount <= 0) {
        return "N/A (0 reviews)";
    }
    const std::string unit = (reviewCount == 1) ? " review)" : " reviews)";
    if (!std::isfinite(rating) || rating < 0.0 || rating > 5.0) {
        return "N/A (" + std::to_string(reviewCount) + unit;
    }
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1) << rating
        << "/5.0 (" << reviewCount << unit;
    return oss.str();
}