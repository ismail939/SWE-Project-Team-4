#include "ui/AdminPortal.h"
#include "models/Doctor.h"
#include "services/RegistrationValidator.h"
#include "services/SpecialityService.h"
#include "ui/SpecialityMenu.h"
#include "utils/InputUtils.h"
#include "utils/PasswordHasher.h"
#include "services/ScheduleService.h"
#include "ui/ScheduleMenu.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

namespace {

std::string toLowerTrimmed(const std::string& raw) {
    std::string s = InputUtils::trim(raw);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return s;
}

std::optional<std::string> matchActiveSpeciality(
    const ISpecialityRepository& repo,
    const std::string& input
) {
    const std::string target = toLowerTrimmed(input);
    if (target.empty()) return std::nullopt;
    for (const auto& spec : repo.getAll()) {
        if (spec.isActive() && toLowerTrimmed(spec.getName()) == target) {
            return spec.getName();
        }
    }
    return std::nullopt;
}

void printActiveSpecialities(std::ostream& out, const std::vector<Speciality>& active) {
    out << "Active specialities: ";
    for (std::size_t i = 0; i < active.size(); ++i) {
        if (i > 0) out << ", ";
        out << active[i].getName();
    }
    out << "\n";
}

bool parseNonNegativeFee(const std::string& feeText, double& outFee) {
    if (feeText.empty()) return false;
    try {
        std::size_t pos = 0;
        double fee = std::stod(feeText, &pos);
        if (pos != feeText.size() || !std::isfinite(fee) || fee < 0.0) {
            return false;
        }
        outFee = fee;
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

AdminPortal::AdminPortal(IDoctorRepository& doctorRepository,
                         const SessionUser& admin,
                         std::istream& in,
                         std::ostream& out,
                         ISpecialityRepository* specialityRepository,
                         IScheduleRepository* scheduleRepository)
    : doctorRepository_(doctorRepository), admin_(admin), in_(in), out_(out),
      specialityRepository_(specialityRepository),
      scheduleRepository_(scheduleRepository) {}

void AdminPortal::renderMenu() const {
    out_ << "\n======================================\n"
         << "         Admin Dashboard\n"
         << "======================================\n"
         << "Welcome, " << admin_.name << " (" << admin_.email << ")\n"
         << "--------------------------------------\n"
         << "1. View doctors\n"
         << "2. Add doctor\n"
         << "3. Edit doctor\n"
         << "4. Deactivate doctor\n"
         << "5. Manage specialities\n"
         << "6. Manage doctor schedules & capacity\n"
         << "0. Logout\n"
         << "--------------------------------------\n";
}

void AdminPortal::listDoctors() const {
    const auto doctors = doctorRepository_.getAll();
    out_ << "\n--- Doctors ---\n";
    if (doctors.empty()) {
        out_ << "No doctors found.\n";
        return;
    }
    for (const auto& doctor : doctors) {
        out_ << doctor.getDoctorId() << ". " << doctor.getName()
             << " | " << doctor.getSpeciality()
             << " | Fee: " << std::fixed << std::setprecision(2)
             << doctor.getConsultationFee()
             << " | " << (doctor.isActive() ? "Active" : "Deactivated") << '\n';
    }
}

void AdminPortal::addDoctor() {
    out_ << "\n--- Add Doctor ---\n";
    out_ << "Enter 0 to cancel (or 'cancel' at Consultation fee).\n";

    std::vector<Speciality> activeSpecialities;
    if (specialityRepository_ != nullptr) {
        SpecialityService specialityService(*specialityRepository_);
        activeSpecialities = specialityService.getActiveSpecialities();
        if (activeSpecialities.empty()) {
            out_ << "[INVALID] No active specialities found. Add one in 'Manage specialities' first.\n";
            return;
        }
    }

    out_ << "Name: ";
    std::string name;
    if (!std::getline(in_, name)) return;
    name = InputUtils::trim(name);
    if (name == "0") return;

    if (!activeSpecialities.empty()) {
        printActiveSpecialities(out_, activeSpecialities);
    }
    out_ << "Speciality: ";
    std::string speciality;
    if (!std::getline(in_, speciality)) return;
    speciality = InputUtils::trim(speciality);
    if (speciality == "0") return;

    out_ << "Consultation fee (0 allowed, 'cancel' to cancel): ";
    std::string feeText;
    if (!std::getline(in_, feeText)) return;
    feeText = InputUtils::trim(feeText);
    if (toLowerTrimmed(feeText) == "cancel") return;

    out_ << "Email: ";
    std::string email;
    if (!std::getline(in_, email)) return;
    email = InputUtils::trim(email);
    if (email == "0") return;

    out_ << "Phone: ";
    std::string phone;
    if (!std::getline(in_, phone)) return;
    phone = InputUtils::trim(phone);
    if (phone == "0") return;

    auto rawPassword = InputUtils::readPassword("Password (or '0' to cancel): ", in_, out_);
    if (!rawPassword.has_value()) return;
    if (*rawPassword == "0") return;
    const std::string password = *rawPassword;

    double fee = -1.0;
    const bool validFee = parseNonNegativeFee(feeText, fee);

    if (name.empty() || speciality.empty() || email.empty() ||
        phone.empty() || password.empty() || !validFee) {
        out_ << "[INVALID] Name, speciality, email, phone, password, and a valid non-negative consultation fee are required.\n";
        return;
    }

    const auto nameError = RegistrationValidator::validateName(name);
    if (nameError.has_value()) {
        out_ << "[INVALID] Name: " << nameError->message << "\n";
        return;
    }

    if (specialityRepository_ != nullptr) {
        auto matched = matchActiveSpeciality(*specialityRepository_, speciality);
        if (!matched.has_value()) {
            out_ << "[INVALID] Speciality: Must match an active speciality.\n";
            return;
        }
        speciality = *matched;
    }

    const auto emailError = RegistrationValidator::validateEmail(email);
    if (emailError.has_value()) {
        out_ << "[INVALID] Email: " << emailError->message << "\n";
        return;
    }
    const auto phoneError = RegistrationValidator::validatePhone(phone);
    if (phoneError.has_value()) {
        out_ << "[INVALID] Phone: " << phoneError->message << "\n";
        return;
    }
    PasswordPolicy passwordPolicy;
    const auto passwordError = RegistrationValidator::validatePassword(password, passwordPolicy);
    if (passwordError.has_value()) {
        out_ << "[INVALID] Password: " << passwordError->message << "\n";
        return;
    }
    for (const auto& existing : doctorRepository_.getAll()) {
        if (RegistrationValidator::normalizeEmail(existing.getEmail()) ==
            RegistrationValidator::normalizeEmail(email)) {
            out_ << "[INVALID] Email: A doctor with this email already exists.\n";
            return;
        }
        if (RegistrationValidator::normalizePhone(existing.getPhone()) ==
            RegistrationValidator::normalizePhone(phone)) {
            out_ << "[INVALID] Phone: A doctor with this phone already exists.\n";
            return;
        }
    }

    const std::string passwordHash = PasswordHasher::hashPassword(password);
    if (passwordHash.empty()) {
        out_ << "[ERROR] Password could not be secured.\n";
        return;
    }

    Doctor doctor(
        doctorRepository_.nextId(),
        RegistrationValidator::trim(name),
        RegistrationValidator::trim(speciality),
        fee,
        RegistrationValidator::normalizeEmail(email),
        RegistrationValidator::normalizePhone(phone),
        passwordHash,
        true
    );
    if (doctorRepository_.add(doctor)) {
        out_ << "[SUCCESS] Doctor added with ID " << doctor.getDoctorId() << ".\n";
    } else {
        out_ << "[ERROR] Doctor could not be saved.\n";
    }
}

void AdminPortal::editDoctor() {
    listDoctors();
    out_ << "\nDoctor ID to edit (0 to cancel): ";
    std::string idText;
    if (!std::getline(in_, idText)) return;

    int id = 0;
    try {
        std::size_t pos = 0;
        const std::string trimmedId = InputUtils::trim(idText);
        id = std::stoi(trimmedId, &pos);
        if (pos != trimmedId.size()) id = 0;
    } catch (...) {
        id = 0;
    }
    if (id == 0) return;

    auto doctor = doctorRepository_.getById(id);
    if (!doctor.has_value()) {
        out_ << "[INVALID] Doctor ID not found.\n";
        return;
    }

    out_ << "\nEditing doctor " << id << ". Press Enter to keep the current value.\n";
    out_ << "Name [" << doctor->getName() << "]: ";
    std::string name;
    if (!std::getline(in_, name)) return;
    name = InputUtils::trim(name);

    if (specialityRepository_ != nullptr) {
        SpecialityService specialityService(*specialityRepository_);
        const auto activeSpecialities = specialityService.getActiveSpecialities();
        if (!activeSpecialities.empty()) {
            printActiveSpecialities(out_, activeSpecialities);
        }
    }
    out_ << "Speciality [" << doctor->getSpeciality() << "]: ";
    std::string speciality;
    if (!std::getline(in_, speciality)) return;
    speciality = InputUtils::trim(speciality);

    out_ << "Consultation fee [" << std::fixed << std::setprecision(2)
         << doctor->getConsultationFee() << "]: ";
    std::string feeText;
    if (!std::getline(in_, feeText)) return;
    feeText = InputUtils::trim(feeText);

    out_ << "Email [" << doctor->getEmail() << "]: ";
    std::string email;
    if (!std::getline(in_, email)) return;
    email = InputUtils::trim(email);

    out_ << "Phone [" << doctor->getPhone() << "]: ";
    std::string phone;
    if (!std::getline(in_, phone)) return;
    phone = InputUtils::trim(phone);

    while (true) {
        const std::string currentStatus =
            doctor->isActive() ? "1 (Active)" : "0 (Deactivated)";
        out_ << "Active status ["
             << currentStatus
             << ", Enter to keep, 1 to activate, 0 to deactivate]: ";
        std::string status;
        if (!std::getline(in_, status)) return;
        status = InputUtils::trim(status);
        if (status.empty()) {
            break;
        }
        if (status == "1") {
            doctor->activate();
            break;
        }
        if (status == "0") {
            doctor->deactivate();
            break;
        }
        out_ << "[INVALID] Active status must be 1 or 0.\n";
    }

    PasswordPolicy passwordPolicy;
    while (true) {
        auto rawPassword = InputUtils::readPassword(
            "New password (Enter to keep current, or '0' to cancel): ",
            in_,
            out_
        );
        if (!rawPassword.has_value()) {
            return;
        }
        if (*rawPassword == "0") {
            out_ << "[INFO] Doctor edit cancelled.\n";
            return;
        }
        if (rawPassword->empty()) {
            break;
        }
        if (auto passwordError =
                RegistrationValidator::validatePassword(*rawPassword, passwordPolicy)) {
            out_ << "[INVALID] Password: " << passwordError->message << "\n";
            out_ << "Please enter a valid password.\n";
            continue;
        }
        const std::string passwordHash = PasswordHasher::hashPassword(*rawPassword);
        if (passwordHash.empty()) {
            out_ << "[ERROR] Password could not be secured. Please try again.\n";
            continue;
        }
        doctor->setPasswordHash(passwordHash);
        break;
    }

    if (!name.empty()) doctor->setName(name);
    if (!speciality.empty()) {
        if (specialityRepository_ != nullptr) {
            auto matched = matchActiveSpeciality(*specialityRepository_, speciality);
            if (!matched.has_value()) {
                out_ << "[INVALID] Speciality: Must match an active speciality.\n";
                return;
            }
            speciality = *matched;
        }
        doctor->setSpeciality(speciality);
    }
    if (!feeText.empty()) {
        double fee = 0.0;
        if (parseNonNegativeFee(feeText, fee)) {
            doctor->setConsultationFee(fee);
        } else {
            out_ << "[INVALID] Consultation fee must be a finite non-negative number.\n";
            return;
        }
    }
    if (!email.empty()) doctor->setEmail(RegistrationValidator::normalizeEmail(email));
    if (!phone.empty()) doctor->setPhone(RegistrationValidator::normalizePhone(phone));
    const auto nameError = RegistrationValidator::validateName(doctor->getName());
    if (nameError.has_value()) {
        out_ << "[INVALID] Name: " << nameError->message << "\n";
        return;
    }
    const auto specialityError = RegistrationValidator::trim(doctor->getSpeciality());
    if (specialityError.empty()) {
        out_ << "[INVALID] Speciality is required.\n";
        return;
    }
    const auto emailError = RegistrationValidator::validateEmail(doctor->getEmail());
    if (emailError.has_value()) {
        out_ << "[INVALID] Email: " << emailError->message << "\n";
        return;
    }
    const auto phoneError = RegistrationValidator::validatePhone(doctor->getPhone());
    if (phoneError.has_value()) {
        out_ << "[INVALID] Phone: " << phoneError->message << "\n";
        return;
    }
    for (const auto& existing : doctorRepository_.getAll()) {
        if (existing.getDoctorId() == doctor->getDoctorId()) continue;
        if (RegistrationValidator::normalizeEmail(existing.getEmail()) ==
            RegistrationValidator::normalizeEmail(doctor->getEmail())) {
            out_ << "[INVALID] Email: A doctor with this email already exists.\n";
            return;
        }
        if (RegistrationValidator::normalizePhone(existing.getPhone()) ==
            RegistrationValidator::normalizePhone(doctor->getPhone())) {
            out_ << "[INVALID] Phone: A doctor with this phone already exists.\n";
            return;
        }
    }

    if (doctorRepository_.update(*doctor)) {
        out_ << "[SUCCESS] Doctor information updated.\n";
    } else {
        out_ << "[ERROR] Doctor could not be updated.\n";
    }
}

void AdminPortal::deactivateDoctor() {
    listDoctors();
    out_ << "\nDoctor ID to deactivate (0 to cancel): ";
    std::string idText;
    if (!std::getline(in_, idText)) return;

    int id = 0;
    try {
        std::size_t pos = 0;
        const std::string trimmedId = InputUtils::trim(idText);
        id = std::stoi(trimmedId, &pos);
        if (pos != trimmedId.size()) id = 0;
    } catch (...) {
        id = 0;
    }
    if (id == 0) return;

    auto doctor = doctorRepository_.getById(id);
    if (!doctor.has_value()) {
        out_ << "[INVALID] Doctor ID not found.\n";
        return;
    }
    if (!doctor->isActive()) {
        out_ << "[INFO] This doctor is already deactivated.\n";
        return;
    }

    doctor->deactivate();
    if (doctorRepository_.update(*doctor)) {
        out_ << "[SUCCESS] Doctor deactivated. Patients can no longer book with him.\n";
    } else {
        out_ << "[ERROR] Doctor could not be deactivated.\n";
    }
}

void AdminPortal::manageSpecialities() {
    if (specialityRepository_ == nullptr) {
        out_ << "[INFO] Speciality repository is not configured.\n";
        return;
    }
    SpecialityService specialityService(*specialityRepository_);
    SpecialityMenu specialityMenu(specialityService, in_, out_);
    specialityMenu.showAdminMenu();
}

void AdminPortal::manageSchedules() {
    if (scheduleRepository_ == nullptr) {
        out_ << "[INFO] Schedule repository is not configured.\n";
        return;
    }
    ScheduleService scheduleService(*scheduleRepository_, doctorRepository_);
    ScheduleMenu scheduleMenu(scheduleService, doctorRepository_, in_, out_);
    scheduleMenu.showAdminMenu();
}

void AdminPortal::run() {
    while (true) {
        InputUtils::clearConsole(out_);
        renderMenu();
        out_ << "Select (0-6): ";
        std::string line;
        if (!std::getline(in_, line)) return;
        line = InputUtils::trim(line);

        if (line == "0") return;
        if (line == "1") listDoctors();
        else if (line == "2") addDoctor();
        else if (line == "3") editDoctor();
        else if (line == "4") deactivateDoctor();
        else if (line == "5") manageSpecialities();
        else if (line == "6") manageSchedules();
        else out_ << "[INVALID] Enter a number from 0 to 6.\n";

        if (line != "0") InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
    }
}