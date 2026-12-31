#include "ui/SpecialityMenu.h"
#include "utils/InputUtils.h"

#include <cctype>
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

bool parseIntStrict(const std::string& value, int& outVal) {
    if (value.empty()) return false;
    for (unsigned char ch : value) {
        if (!std::isdigit(ch)) return false;
    }
    try {
        std::size_t pos = 0;
        int parsed = std::stoi(value, &pos);
        if (pos != value.size()) return false;
        outVal = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

SpecialityMenu::SpecialityMenu(
    SpecialityService& service,
    std::istream& in,
    std::ostream& out
)
    : service_(service), in_(in), out_(out) {}

void SpecialityMenu::listAll() const {
    const auto items = service_.getAllSpecialities();
    out_ << "\n--- Specialities ---\n";
    if (items.empty()) {
        out_ << "No specialities found.\n";
        return;
    }
    for (const auto& s : items) {
        out_ << s.getId() << ". " << s.getName()
             << " [" << (s.isActive() ? "Active" : "Inactive") << "]\n";
    }
}

void SpecialityMenu::handleAdd() {
    auto name = readTrimmedLine(in_, out_, "Enter speciality name (or '0' to cancel): ");
    if (!name.has_value() || *name == "0") return;

    std::string err;
    if (service_.addSpeciality(*name, err)) out_ << "Added successfully.\n";
    else out_ << "Error: " << err << "\n";
}

void SpecialityMenu::handleRename() {
    listAll();
    auto idStr = readTrimmedLine(in_, out_, "Enter ID to rename (or '0' to cancel): ");
    if (!idStr.has_value() || *idStr == "0") return;

    int id = 0;
    if (!parseIntStrict(*idStr, id) || id <= 0) {
        out_ << "Invalid ID.\n";
        return;
    }

    auto newName = readTrimmedLine(in_, out_, "Enter new name (or '0' to cancel): ");
    if (!newName.has_value() || *newName == "0") return;

    std::string err;
    if (service_.renameSpeciality(id, *newName, err)) out_ << "Renamed successfully.\n";
    else out_ << "Error: " << err << "\n";
}

void SpecialityMenu::handleDeactivate() {
    listAll();
    auto idStr = readTrimmedLine(in_, out_, "Enter ID to deactivate (or '0' to cancel): ");
    if (!idStr.has_value() || *idStr == "0") return;

    int id = 0;
    if (!parseIntStrict(*idStr, id) || id <= 0) {
        out_ << "Invalid ID.\n";
        return;
    }

    std::string err;
    if (service_.deactivateSpeciality(id, err)) out_ << "Deactivated successfully.\n";
    else out_ << "Error: " << err << "\n";
}

void SpecialityMenu::showAdminMenu() {
    while (true) {
        out_ << "\n=== Admin Portal - Manage Specialities ===\n"
             << "1. View all specialities\n"
             << "2. Add speciality\n"
             << "3. Rename speciality\n"
             << "4. Deactivate speciality\n"
             << "0. Back\n";

        auto line = readTrimmedLine(in_, out_, "Choice: ");
        if (!line.has_value()) {
            return; // Stop cleanly on EOF
        }

        int choice = -1;
        if (!parseIntStrict(*line, choice) || choice < 0 || choice > 4) {
            out_ << "Invalid choice.\n";
            continue;
        }

        if (choice == 0) break;
        if (choice == 1) listAll();
        else if (choice == 2) handleAdd();
        else if (choice == 3) handleRename();
        else if (choice == 4) handleDeactivate();

        if (!in_) return;
    }
}

void SpecialityMenu::showPatientBrowse() {
    const auto active = service_.getActiveSpecialities();
    out_ << "\n--- Available Specialities ---\n";
    if (active.empty()) {
        out_ << "No active specialities.\n";
        return;
    }
    for (const auto& s : active) {
        out_ << s.getId() << ". " << s.getName() << "\n";
    }
}