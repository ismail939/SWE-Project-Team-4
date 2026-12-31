#include "ui/ScheduleMenu.h"
#include "utils/InputUtils.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <optional>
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

std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

bool parseStrictInt(const std::string& raw, int& outValue) {
    if (raw.empty()) return false;
    std::size_t start = (raw[0] == '-') ? 1 : 0;
    if (start == raw.size()) return false;
    for (std::size_t i = start; i < raw.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(raw[i]))) return false;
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

std::string parseDayInput(const std::string& raw) {
    static constexpr std::array<const char*, 7> kDays = {
        "Sunday", "Monday", "Tuesday", "Wednesday",
        "Thursday", "Friday", "Saturday"
    };
    int dayNumber = 0;
    if (parseStrictInt(raw, dayNumber) && dayNumber >= 1 && dayNumber <= 7) {
        return kDays[static_cast<std::size_t>(dayNumber - 1)];
    }
    return ScheduleService::canonicalizeDay(raw);
}

bool parseYesNo(const std::string& raw, bool& outValue) {
    const std::string lower = toLower(raw);
    if (lower == "y" || lower == "yes" || lower == "true") {
        outValue = true;
        return true;
    }
    if (lower == "n" || lower == "no" || lower == "false") {
        outValue = false;
        return true;
    }
    return false;
}

} // namespace

ScheduleMenu::ScheduleMenu(
    ScheduleService& service,
    IDoctorRepository& doctorRepository,
    std::istream& in,
    std::ostream& out
)
    : service_(service),
      doctorRepository_(doctorRepository),
      in_(in),
      out_(out) {}

void ScheduleMenu::listDoctors() const {
    const auto doctors = doctorRepository_.getAll();
    out_ << "\n--- Doctors ---\n";
    if (doctors.empty()) {
        out_ << "No doctors found.\n";
        return;
    }
    for (const auto& doctor : doctors) {
        out_ << doctor.getDoctorId() << ". " << doctor.getName()
             << " | " << doctor.getSpeciality()
             << " | " << (doctor.isActive() ? "Active" : "Deactivated") << '\n';
    }
}

void ScheduleMenu::printScheduleRow(const DoctorSchedule& schedule) const {
    const std::string hours =
        (schedule.getStartTime().empty() && schedule.getEndTime().empty())
            ? "-"
            : (schedule.getStartTime() + "-" + schedule.getEndTime());
    out_ << "ID " << schedule.getScheduleId()
         << " | " << schedule.getDayOfWeek()
         << " | Hours: " << hours
         << " | Max: " << schedule.getMaxPatients()
         << " | Status: " << (schedule.isOff() ? "Off" : "Working") << '\n';
}

void ScheduleMenu::printDoctorSchedules(int doctorId) const {
    const auto doctor = doctorRepository_.getById(doctorId);
    out_ << "\n--- Schedule for "
         << (doctor.has_value() ? doctor->getName() : ("Doctor #" + std::to_string(doctorId)))
         << " ---\n";
    const auto schedules = service_.getSchedulesByDoctor(doctorId);
    if (schedules.empty()) {
        out_ << "No schedules configured for this doctor yet.\n";
        return;
    }
    for (const auto& schedule : schedules) {
        printScheduleRow(schedule);
    }
}

bool ScheduleMenu::selectDoctor(int& outDoctorId) {
    if (doctorRepository_.getAll().empty()) {
        out_ << "\nNo doctors found. Add a doctor first.\n";
        return false;
    }

    listDoctors();
    auto idStr = readTrimmedLine(in_, out_, "\nEnter Doctor ID (or '0' to cancel): ");
    if (!idStr.has_value() || *idStr == "0") {
        return false;
    }

    int doctorId = 0;
    if (!parseStrictInt(*idStr, doctorId) || doctorId <= 0) {
        out_ << "[INVALID] Invalid doctor ID.\n";
        return false;
    }
    if (!doctorRepository_.getById(doctorId).has_value()) {
        out_ << "[INVALID] Doctor ID not found.\n";
        return false;
    }

    outDoctorId = doctorId;
    return true;
}

std::optional<DoctorSchedule> ScheduleMenu::selectDoctorSchedule(
    int doctorId,
    const std::string& prompt
) {
    if (service_.getSchedulesByDoctor(doctorId).empty()) {
        printDoctorSchedules(doctorId);
        return std::nullopt;
    }

    printDoctorSchedules(doctorId);
    auto idStr = readTrimmedLine(in_, out_, prompt);
    if (!idStr.has_value() || *idStr == "0") {
        return std::nullopt;
    }

    int scheduleId = 0;
    if (!parseStrictInt(*idStr, scheduleId) || scheduleId <= 0) {
        out_ << "[INVALID] Invalid schedule ID.\n";
        return std::nullopt;
    }

    auto existing = service_.getScheduleById(scheduleId);
    if (!existing.has_value() || existing->getDoctorId() != doctorId) {
        out_ << "[INVALID] Schedule ID not found for this doctor.\n";
        return std::nullopt;
    }
    return existing;
}

void ScheduleMenu::handleViewDoctorSchedule() {
    int doctorId = 0;
    if (!selectDoctor(doctorId)) return;
    printDoctorSchedules(doctorId);
}

void ScheduleMenu::handleAddSchedule() {
    int doctorId = 0;
    if (!selectDoctor(doctorId)) return;

    printDoctorSchedules(doctorId);
    out_ << "\nDays: 1=Sunday, 2=Monday, 3=Tuesday, 4=Wednesday, 5=Thursday, 6=Friday, 7=Saturday\n";
    auto dayInput = readTrimmedLine(
        in_, out_, "Day of week (Sunday-Saturday or 1-7, '0' to cancel): "
    );
    if (!dayInput.has_value() || *dayInput == "0") return;

    const std::string canonicalDay = parseDayInput(*dayInput);
    if (canonicalDay.empty()) {
        out_ << "[INVALID] Invalid day. Enter Sunday-Saturday or 1-7.\n";
        return;
    }

    auto offInput = readTrimmedLine(in_, out_, "Mark day as Off? (y/n, '0' to cancel): ");
    if (!offInput.has_value() || *offInput == "0") return;

    bool isOff = false;
    if (!parseYesNo(*offInput, isOff)) {
        out_ << "[INVALID] Enter y or n.\n";
        return;
    }

    auto startInput = readTrimmedLine(
        in_, out_,
        isOff
            ? "Start time HH:MM (Enter to leave empty, '0' to cancel): "
            : "Start time HH:MM (e.g., 09:00, '0' to cancel): "
    );
    if (!startInput.has_value() || *startInput == "0") return;

    auto endInput = readTrimmedLine(
        in_, out_,
        isOff
            ? "End time HH:MM (Enter to leave empty, '0' to cancel): "
            : "End time HH:MM (e.g., 17:00, '0' to cancel): "
    );
    if (!endInput.has_value() || *endInput == "0") return;

    auto maxInput = readTrimmedLine(
        in_, out_,
        isOff
            ? "Max patients (0 allowed, 'c' to cancel): "
            : "Max patients (> 0, 'c' to cancel): "
    );
    if (!maxInput.has_value()) return;
    const std::string maxLower = toLower(*maxInput);
    if (maxLower == "c" || maxLower == "cancel") return;

    int maxPatients = 0;
    if (!parseStrictInt(*maxInput, maxPatients)) {
        out_ << "[INVALID] Max patients must be an integer.\n";
        return;
    }

    std::string err;
    if (service_.addSchedule(doctorId, canonicalDay, *startInput, *endInput, maxPatients, isOff, err)) {
        out_ << "[SUCCESS] Schedule added.\n";
    } else {
        out_ << "[INVALID] " << err << '\n';
    }
}

void ScheduleMenu::handleEditSchedule() {
    int doctorId = 0;
    if (!selectDoctor(doctorId)) return;

    auto existing = selectDoctorSchedule(doctorId, "\nSchedule ID to edit (or '0' to cancel): ");
    if (!existing.has_value()) return;

    out_ << "\nEditing schedule ID " << existing->getScheduleId()
         << ". Press Enter to keep current value.\n";

    auto dayInput = readTrimmedLine(
        in_, out_,
        "Day of week [" + existing->getDayOfWeek() + "] (Sunday-Saturday or 1-7, Enter to keep): "
    );
    if (!dayInput.has_value()) return;
    std::string day = existing->getDayOfWeek();
    if (!dayInput->empty()) {
        day = parseDayInput(*dayInput);
        if (day.empty()) {
            out_ << "[INVALID] Invalid day. Enter Sunday-Saturday or 1-7.\n";
            return;
        }
    }

    auto offInput = readTrimmedLine(
        in_, out_,
        "Mark day as Off? [" + std::string(existing->isOff() ? "Yes" : "No") + "] (y/n, Enter to keep): "
    );
    if (!offInput.has_value()) return;
    bool isOff = existing->isOff();
    if (!offInput->empty() && !parseYesNo(*offInput, isOff)) {
        out_ << "[INVALID] Enter y or n.\n";
        return;
    }

    auto startInput = readTrimmedLine(
        in_, out_,
        "Start time HH:MM [" + (existing->getStartTime().empty() ? "empty" : existing->getStartTime()) +
            "] (Enter to keep, '-' to clear): "
    );
    if (!startInput.has_value()) return;
    std::string startTime = existing->getStartTime();
    if (*startInput == "-") startTime.clear();
    else if (!startInput->empty()) startTime = *startInput;

    auto endInput = readTrimmedLine(
        in_, out_,
        "End time HH:MM [" + (existing->getEndTime().empty() ? "empty" : existing->getEndTime()) +
            "] (Enter to keep, '-' to clear): "
    );
    if (!endInput.has_value()) return;
    std::string endTime = existing->getEndTime();
    if (*endInput == "-") endTime.clear();
    else if (!endInput->empty()) endTime = *endInput;

    auto maxInput = readTrimmedLine(
        in_, out_,
        "Max patients [" + std::to_string(existing->getMaxPatients()) + "] (Enter to keep): "
    );
    if (!maxInput.has_value()) return;
    int maxPatients = existing->getMaxPatients();
    if (!maxInput->empty() && !parseStrictInt(*maxInput, maxPatients)) {
        out_ << "[INVALID] Max patients must be an integer.\n";
        return;
    }

    std::string err;
    if (service_.updateSchedule(existing->getScheduleId(), day, startTime, endTime, maxPatients, isOff, err)) {
        out_ << "[SUCCESS] Schedule updated.\n";
    } else {
        out_ << "[INVALID] " << err << '\n';
    }
}

void ScheduleMenu::handleUpdateCapacity() {
    int doctorId = 0;
    if (!selectDoctor(doctorId)) return;

    auto existing = selectDoctorSchedule(
        doctorId, "\nSchedule ID to update capacity (or '0' to cancel): "
    );
    if (!existing.has_value()) return;

    auto maxInput = readTrimmedLine(
        in_, out_,
        "New max patients for " + existing->getDayOfWeek() +
            " (current: " + std::to_string(existing->getMaxPatients()) + ", 'c' to cancel): "
    );
    if (!maxInput.has_value()) return;
    const std::string maxLower = toLower(*maxInput);
    if (maxLower == "c" || maxLower == "cancel") return;

    int maxPatients = 0;
    if (!parseStrictInt(*maxInput, maxPatients)) {
        out_ << "[INVALID] Max patients must be an integer.\n";
        return;
    }

    std::string err;
    if (service_.updateCapacity(existing->getScheduleId(), maxPatients, err)) {
        out_ << "[SUCCESS] Capacity updated.\n";
    } else {
        out_ << "[INVALID] " << err << '\n';
    }
}

void ScheduleMenu::handleToggleOffDay() {
    int doctorId = 0;
    if (!selectDoctor(doctorId)) return;

    auto existing = selectDoctorSchedule(
        doctorId, "\nSchedule ID to toggle Off/Working (or '0' to cancel): "
    );
    if (!existing.has_value()) return;

    const bool targetOff = !existing->isOff();
    std::string err;
    if (service_.setDayOff(existing->getScheduleId(), targetOff, err)) {
        out_ << "[SUCCESS] " << existing->getDayOfWeek()
             << " marked as " << (targetOff ? "Off" : "Working") << ".\n";
    } else {
        out_ << "[INVALID] " << err << '\n';
    }
}

void ScheduleMenu::handleDeleteSchedule() {
    int doctorId = 0;
    if (!selectDoctor(doctorId)) return;

    auto existing = selectDoctorSchedule(
        doctorId, "\nSchedule ID to delete (or '0' to cancel): "
    );
    if (!existing.has_value()) return;

    std::string err;
    if (service_.deleteSchedule(existing->getScheduleId(), err)) {
        out_ << "[SUCCESS] Schedule deleted.\n";
    } else {
        out_ << "[INVALID] " << err << '\n';
    }
}

void ScheduleMenu::showAdminMenu() {
    while (true) {
        out_ << "\n=== Admin Portal - Manage Doctor Schedules & Capacity ===\n"
             << "1. View doctor schedule\n"
             << "2. Add schedule day\n"
             << "3. Edit schedule day\n"
             << "4. Update daily capacity (max patients)\n"
             << "5. Toggle day Off / Working\n"
             << "6. Delete schedule day\n"
             << "0. Back\n";

        auto line = readTrimmedLine(in_, out_, "Choice: ");
        if (!line.has_value()) {
            return;
        }

        int choice = -1;
        if (!parseStrictInt(*line, choice) || choice < 0 || choice > 6) {
            out_ << "[INVALID] Enter a number from 0 to 6.\n";
            continue;
        }

        if (choice == 0) break;
        if (choice == 1) handleViewDoctorSchedule();
        else if (choice == 2) handleAddSchedule();
        else if (choice == 3) handleEditSchedule();
        else if (choice == 4) handleUpdateCapacity();
        else if (choice == 5) handleToggleOffDay();
        else if (choice == 6) handleDeleteSchedule();

        if (!in_) return;
    }
}
