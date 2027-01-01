#include "ui/PatientPortal.h"
#include "utils/InputUtils.h"

#include <cctype>
#include <cstddef>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>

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
    std::ostream& out
)
    : patient_(patient),
      in_(in),
      out_(out),
      discoveryService_(specialityRepository, doctorRepository, scheduleRepository) {}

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
    const SpecialitySummary& speciality
) const {
    out_ << "\n--- Doctors in " << speciality.name << " ---\n";
    if (!speciality.description.empty()) {
        out_ << "Description: " << speciality.description << "\n";
    }
    out_ << "--------------------------------------\n";

    const auto doctors = discoveryService_.getDoctorsBySpecialityId(speciality.id);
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
            continue;
        }

        if (choice == 0) {
            return;
        }

        InputUtils::clearConsole(out_);
        displayDoctorsForSpeciality(specialities[static_cast<std::size_t>(choice - 1)]);
        InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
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
