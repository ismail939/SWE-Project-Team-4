#include "ui/PatientPortal.h"
#include "services/ReservationService.h"
#include <ctime>
#include "utils/InputUtils.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <iomanip>
#include <ios>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace {

std::optional<std::string> readTrimmedLine(
    std::istream& in,
    std::ostream& out,
    const std::string& prompt
) {
    out << prompt << std::flush;
    std::string line;
    if (!std::getline(in, line)) {
        return std::nullopt;
    }
    return InputUtils::trim(line);
}

std::string toLowerCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

bool parseStrictInt(const std::string& raw, int& outValue) {
    if (raw.empty()) return false;
    for (unsigned char ch : raw) {
        if (!std::isdigit(ch)) return false;
    }
    try {
        std::size_t pos = 0;
        const int parsed = std::stoi(raw, &pos);
        if (pos != raw.size()) return false;
        outValue = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

std::string formatFee(double fee) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << fee << " EGP";
    return oss.str();
}

} // namespace

PatientPortal::PatientPortal(
    const SessionUser& patient,
    ISpecialityRepository& specialityRepository,
    IDoctorRepository& doctorRepository,
    IScheduleRepository* scheduleRepository,
    std::istream& in,
    std::ostream& out,
    DoctorDiscoveryService::BookedCountProvider bookedCountProvider,
    ReservationCallback onOpenReservation
)
    : patient_(patient),
      in_(in),
      out_(out),
      discoveryService_(
          specialityRepository,
          doctorRepository,
          scheduleRepository,
          std::move(bookedCountProvider)
      ),
      onOpenReservation_(std::move(onOpenReservation)) {}

void PatientPortal::setReservationService(ReservationService* reservationService) {
    reservationService_ = reservationService;
}

void PatientPortal::renderMenu() const {
    out_ << "\n======================================\n"
         << "         Patient Dashboard\n"
         << "======================================\n"
         << "Welcome, " << patient_.name << " (" << patient_.email << ")\n"
         << "--------------------------------------\n"
         << "1. Browse Specialities & Doctors\n"
         << "0. Logout\n"
         << "--------------------------------------\n";
}

void PatientPortal::displaySpecialities(
    const std::vector<SpecialitySummary>& specialities
) const {
    out_ << "\n--- Available Specialities ---\n";
    if (specialities.empty()) {
        out_ << "No specialities available.\n";
        return;
    }
    for (std::size_t i = 0; i < specialities.size(); ++i) {
        const auto& s = specialities[i];
        const std::string desc =
            s.description.empty() ? "No description provided." : s.description;
        const std::string countLabel =
            (s.doctorCount == 1) ? " doctor" : " doctors";
        out_ << (i + 1) << ". " << s.name
             << " (" << s.doctorCount << countLabel << ")\n"
             << "   Description: " << desc << "\n";
    }
    out_ << "0. Back\n";
}

void PatientPortal::displayDoctorsForSpeciality(
    const SpecialitySummary& speciality,
    const std::vector<DoctorListing>& doctors
) const {
    out_ << "\n--- Doctors in " << speciality.name << " ---\n";
    if (!speciality.description.empty()) {
        out_ << "Description: " << speciality.description << "\n";
    }
    out_ << "--------------------------------------\n";

    if (doctors.empty()) {
        out_ << "No doctors available in this speciality.\n";
        return;
    }

    for (std::size_t i = 0; i < doctors.size(); ++i) {
        const auto& doc = doctors[i];
        out_ << (i + 1) << ". " << doc.name << "\n"
             << "   Consultation Fee: " << formatFee(doc.consultationFee) << "\n"
             << "   Rating: " << DoctorDiscoveryService::formatRating(doc.rating, doc.reviewCount) << "\n"
             << "   Availability: " << doc.availabilitySummary << "\n";
    }
    out_ << "0. Back\n";
}

void PatientPortal::displayWeeklySchedule(
    const DoctorWeeklySchedule& weekly,
    std::vector<std::size_t>& outBookableDayIndices
) const {
    outBookableDayIndices.clear();
    out_ << "\n======================================\n"
         << "      Weekly Schedule & Capacity\n"
         << "======================================\n"
         << "Doctor:           " << weekly.doctorName << "\n"
         << "Speciality:       " << weekly.speciality << "\n"
         << "Consultation Fee: " << formatFee(weekly.consultationFee) << "\n"
         << "Rating:           " << DoctorDiscoveryService::formatRating(weekly.rating, weekly.reviewCount) << "\n"
         << "--------------------------------------------------------------------------\n";

    if (!weekly.scheduleSourceAvailable) {
        out_ << "Schedule unavailable. Booking is disabled.\n"
             << "--------------------------------------------------------------------------\n";
        return;
    }

    const std::ios::fmtflags prevFlags = out_.flags();
    out_ << std::left
         << std::setw(10) << "Day" << " | "
         << std::setw(12) << "Hours" << " | "
         << std::setw(10) << "Booked/Max" << " | "
         << std::setw(20) << "Status" << " | "
         << "Action\n"
         << "--------------------------------------------------------------------------\n";

    for (std::size_t i = 0; i < weekly.days.size(); ++i) {
        const auto& day = weekly.days[i];
        std::string actionText = "Disabled";
        if (day.canBook) {
            outBookableDayIndices.push_back(i);
            actionText = "[" + std::to_string(outBookableDayIndices.size()) + "] Book";
        }
        out_ << std::left
             << std::setw(10) << day.dayOfWeek << " | "
             << std::setw(12) << day.formatHours() << " | "
             << std::setw(10) << day.formatCapacity() << " | "
             << std::setw(20) << day.formatStatus() << " | "
             << actionText << "\n";
    }
    out_.flags(prevFlags);

    if (outBookableDayIndices.empty()) {
        out_ << "\nNo days are currently available for booking.\n";
    }
    out_ << "--------------------------------------------------------------------------\n";
}

void PatientPortal::showReservationConfirmation(
    int doctorId,
    const std::string& dayOfWeek
) {
    while (true) {
        InputUtils::clearConsole(out_);
        const auto weekly = discoveryService_.getDoctorWeeklySchedule(doctorId);
        const auto day = discoveryService_.getDoctorDaySchedule(doctorId, dayOfWeek);

        if (!weekly.has_value() || !weekly->scheduleSourceAvailable ||
            !day.has_value() || !day->canBook) {
            out_ << "\n[INVALID] This day is no longer available for booking.\n";
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            return;
        }

        out_ << "\n======================================\n"
             << "       Reservation Confirmation\n"
             << "======================================\n"
             << "Patient:          " << patient_.name << "\n"
             << "Doctor:           " << weekly->doctorName << "\n"
             << "Speciality:       " << weekly->speciality << "\n"
             << "Consultation Fee: " << formatFee(weekly->consultationFee) << "\n"
             << "Day:              " << day->dayOfWeek << "\n"
             << "Clinic Hours:     " << day->formatHours() << "\n"
             << "Capacity:         " << day->formatCapacity()
             << " (" << day->remainingCapacity << " remaining)\n"
             << "--------------------------------------\n"
             << "1. Confirm & Continue to Booking\n"
             << "0. Back to Weekly Schedule\n"
             << "--------------------------------------\n";

        auto line = readTrimmedLine(in_, out_, "Select (0-1): ");
        if (!line.has_value()) {
            return;
        }

        if (*line == "0") {
            return;
        }
        if (*line == "1") {
            const auto freshDay = discoveryService_.getDoctorDaySchedule(doctorId, dayOfWeek);
            if (!freshDay.has_value() || !freshDay->canBook) {
                out_ << "\n[INVALID] This day is no longer available for booking.\n";
                InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
                return;
            }

            ReservationSelection selection;
            selection.doctorId = weekly->doctorId;
            selection.doctorName = weekly->doctorName;
            selection.speciality = weekly->speciality;
            selection.consultationFee = weekly->consultationFee;
            selection.dayOfWeek = freshDay->dayOfWeek;
            selection.startTime = freshDay->startTime;
            selection.endTime = freshDay->endTime;
            selection.bookedPatients = freshDay->bookedPatients;
            selection.maxPatients = freshDay->maxPatients;
            selection.remainingCapacity = freshDay->remainingCapacity;

            if (onOpenReservation_) {
                onOpenReservation_(selection);
            } else if (reservationService_ != nullptr) {
                const long long nowEpoch = static_cast<long long>(std::time(nullptr));
                const int scheduleId = freshDay->scheduleId;
                const auto res = reservationService_->createTemporaryReservation(
                    scheduleId,
                    selection.doctorId,
                    patient_.userId,
                    selection.dayOfWeek,
                    nowEpoch);
                if (res.success) {
                    out_ << "\n[PENDING PAYMENT] Temporary reservation created: "
                         << res.appointment.getAppointmentId()
                         << " (expires in 15 minutes).\n";
                } else {
                    out_ << "\n[REJECTED] " << res.message << "\n";
                }
                InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            } else {
                out_ << "\n[INFO] Reservation confirmation ready for "
                     << selection.doctorName << " on " << selection.dayOfWeek
                     << " (" << selection.startTime << "-" << selection.endTime
                     << "). Booking persistence & payment module is not connected yet.\n";
                InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            }
            return;
        }

        out_ << "[INVALID] Enter 0 or 1.\n";
        InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
        if (!in_) return;
    }
}

void PatientPortal::viewDoctorWeeklySchedule(int doctorId) {
    while (true) {
        InputUtils::clearConsole(out_);
        const auto weekly = discoveryService_.getDoctorWeeklySchedule(doctorId);
        if (!weekly.has_value()) {
            out_ << "\n[INFO] This doctor is no longer available.\n";
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            return;
        }

        std::vector<std::size_t> bookableDayIndices;
        displayWeeklySchedule(*weekly, bookableDayIndices);
        out_ << "0. Back to Doctors\n";

        if (!weekly->scheduleSourceAvailable) {
            auto line = readTrimmedLine(in_, out_, "Select (0 to back): ");
            if (!line.has_value() || *line == "0") {
                return;
            }
            out_ << "[INVALID] Schedule is unavailable. Enter 0 to go back.\n";
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            if (!in_) return;
            continue;
        }

        const std::string prompt = bookableDayIndices.empty()
            ? "Select (0 to back): "
            : "Select a Book option (1-" + std::to_string(bookableDayIndices.size()) +
                  ", or 0 to back): ";

        auto line = readTrimmedLine(in_, out_, prompt);
        if (!line.has_value()) {
            return;
        }

        int choice = -1;
        if (!parseStrictInt(*line, choice)) {
            const std::string lowerInput = toLowerCopy(*line);
            bool matchedDisabledDay = false;
            for (const auto& day : weekly->days) {
                if (toLowerCopy(day.dayOfWeek) == lowerInput && !day.canBook) {
                    out_ << "[DISABLED] Booking is unavailable for "
                         << day.dayOfWeek << " (" << day.formatStatus() << ").\n";
                    matchedDisabledDay = true;
                    break;
                }
            }
            if (!matchedDisabledDay) {
                if (bookableDayIndices.empty()) {
                    out_ << "[INVALID] No bookable days available. Enter 0 to go back.\n";
                } else {
                    out_ << "[INVALID] Enter a number from 0 to "
                         << bookableDayIndices.size() << ".\n";
                }
            }
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            if (!in_) return;
            continue;
        }

        if (choice == 0) {
            return;
        }

        if (choice < 0 || static_cast<std::size_t>(choice) > bookableDayIndices.size()) {
            if (bookableDayIndices.empty()) {
                out_ << "[INVALID] No bookable days available. Enter 0 to go back.\n";
            } else {
                out_ << "[INVALID] Enter a number from 0 to "
                     << bookableDayIndices.size() << ".\n";
            }
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            if (!in_) return;
            continue;
        }

        const std::size_t dayIndex = bookableDayIndices[static_cast<std::size_t>(choice - 1)];
        showReservationConfirmation(weekly->doctorId, weekly->days[dayIndex].dayOfWeek);
        if (!in_) return;
    }
}

void PatientPortal::browseDoctorsForSpeciality(const SpecialitySummary& speciality) {
    while (true) {
        InputUtils::clearConsole(out_);
        const auto doctors = discoveryService_.getDoctorsBySpecialityId(speciality.id);
        displayDoctorsForSpeciality(speciality, doctors);

        if (doctors.empty()) {
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            return;
        }

        const std::string prompt =
            "Select a doctor to view weekly schedule (1-" + std::to_string(doctors.size()) +
            ", or 0 to back): ";
        auto line = readTrimmedLine(in_, out_, prompt);
        if (!line.has_value()) {
            return;
        }

        int choice = -1;
        if (!parseStrictInt(*line, choice) ||
            choice < 0 ||
            static_cast<std::size_t>(choice) > doctors.size()) {
            out_ << "[INVALID] Enter a number from 0 to " << doctors.size() << ".\n";
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            if (!in_) return;
            continue;
        }

        if (choice == 0) {
            return;
        }

        viewDoctorWeeklySchedule(doctors[static_cast<std::size_t>(choice - 1)].doctorId);
        if (!in_) return;
    }
}

void PatientPortal::browseSpecialities() {
    while (true) {
        InputUtils::clearConsole(out_);
        const auto specialities = discoveryService_.getAvailableSpecialities();
        displaySpecialities(specialities);

        if (specialities.empty()) {
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            return;
        }

        const std::string prompt =
            "Select a speciality (1-" + std::to_string(specialities.size()) +
            ", or 0 to back): ";
        auto line = readTrimmedLine(in_, out_, prompt);
        if (!line.has_value()) {
            return;
        }

        int choice = -1;
        if (!parseStrictInt(*line, choice) ||
            choice < 0 ||
            static_cast<std::size_t>(choice) > specialities.size()) {
            out_ << "[INVALID] Enter a number from 0 to " << specialities.size() << ".\n";
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            if (!in_) return;
            continue;
        }

        if (choice == 0) {
            return;
        }

        browseDoctorsForSpeciality(specialities[static_cast<std::size_t>(choice - 1)]);
        if (!in_) return;
    }
}

void PatientPortal::run() {
    while (true) {
        InputUtils::clearConsole(out_);
        renderMenu();
        auto line = readTrimmedLine(in_, out_, "Select (0-1): ");
        if (!line.has_value()) {
            return;
        }

        if (*line == "0") {
            out_ << "\nLogged out successfully.\n";
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
            return;
        }
        if (*line == "1") {
            browseSpecialities();
            if (!in_) return;
        } else {
            out_ << "[INVALID] Enter 0 or 1.\n";
            InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
        }
    }
}