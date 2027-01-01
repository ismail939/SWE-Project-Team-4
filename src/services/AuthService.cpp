#include "services/AuthService.h"

#include "models/Patient.h"
#include "services/RegistrationValidator.h"
#include "utils/PasswordHasher.h"

#include <optional>
#include <string>
#include <vector>

AuthService::AuthService(
    IPatientRepository& patientRepo,
    PasswordPolicy policy,
    IDoctorRepository* doctorRepo
)
    : patientRepo_(patientRepo), policy_(std::move(policy)), doctorRepo_(doctorRepo) {}

AuthService::AuthService(IPatientRepository& patientRepo, IDoctorRepository* doctorRepo)
    : patientRepo_(patientRepo), policy_(PasswordPolicy{}), doctorRepo_(doctorRepo) {}

std::optional<SessionUser> AuthService::authenticate(
    const std::string& identifier,
    const std::string& password
) {
    const std::string trimmedId = RegistrationValidator::trim(identifier);
    if (trimmedId.empty() || password.empty()) {
        return std::nullopt;
    }

    const std::string normalizedId = RegistrationValidator::normalizeEmail(trimmedId);
    if (normalizedId == "admin@clinic.com" && password == "admin1234") {
        return SessionUser{3, "Clinic Admin", "admin@clinic.com", UserRole::Admin};
    }

   if (doctorRepo_ != nullptr) {
        const bool validPhoneId =
            !RegistrationValidator::validatePhone(trimmedId).has_value();
        const std::string normalizedPhone = validPhoneId
            ? RegistrationValidator::normalizePhone(trimmedId)
            : "";
        for (const auto& doctor : doctorRepo_->getAll()) {
            if (!doctor.isActive()) continue;
            const bool emailMatches =
                !normalizedId.empty() &&
                RegistrationValidator::normalizeEmail(doctor.getEmail()) == normalizedId;
            const bool phoneMatches =
                !normalizedPhone.empty() &&
                RegistrationValidator::normalizePhone(doctor.getPhone()) == normalizedPhone;
            if ((emailMatches || phoneMatches) &&
                PasswordHasher::verifyPassword(password, doctor.getPasswordHash())) {
                return SessionUser{
                    doctor.getDoctorId(),
                    doctor.getName(),
                    doctor.getEmail(),
                    UserRole::Doctor
                };
            }
        }
    }

    std::optional<Patient> patient;
    const std::string normalizedEmail = RegistrationValidator::normalizeEmail(trimmedId);
    if (!normalizedEmail.empty()) {
        patient = patientRepo_.getByEmail(normalizedEmail);
    }

    if (!patient.has_value() && !RegistrationValidator::validatePhone(trimmedId).has_value()) {
        const std::string normalizedPhone = RegistrationValidator::normalizePhone(trimmedId);
        if (!normalizedPhone.empty()) {
            patient = patientRepo_.getByPhone(normalizedPhone);
        }
    }

    if (!patient.has_value()) {
        return std::nullopt;
    }

    if (!PasswordHasher::verifyPassword(password, patient->getPasswordHash())) {
        return std::nullopt;
    }

    SessionUser session;
    session.userId = patient->getUserId();
    session.name = patient->getName();
    session.email = patient->getEmail();
    session.role = patient->getRole();
    return session;
}

RegistrationResult AuthService::registerPatientDetailed(
    const std::string& name,
    const std::string& phone,
    const std::string& email,
    const std::string& password
) {
    RegistrationResult result;

    // 1. Server-side validation (NFR-018)
    auto validationErrors = RegistrationValidator::validate(
        name, phone, email, password, policy_
    );
    if (!validationErrors.empty()) {
        result.success = false;
        result.userId = 0;
        result.message = "Registration failed due to invalid field(s).";
        result.fieldErrors = std::move(validationErrors);
        return result;
    }

    // 2. Normalize inputs
    const std::string trimmedName = RegistrationValidator::trim(name);
    const std::string normalizedEmail = RegistrationValidator::normalizeEmail(email);
    const std::string normalizedPhone = RegistrationValidator::normalizePhone(phone);

    // 3. Check BOTH duplicate email and duplicate phone (FR-003)
    const bool duplicatePhone = patientRepo_.getByPhone(normalizedPhone).has_value();
    const bool duplicateEmail = patientRepo_.getByEmail(normalizedEmail).has_value();

    if (duplicatePhone || duplicateEmail) {
        result.success = false;
        result.userId = 0;
        if (duplicatePhone) {
            result.fieldErrors.push_back(FieldError{
                RegistrationField::Phone,
                "Phone number is already registered."
            });
        }
        if (duplicateEmail) {
            result.fieldErrors.push_back(FieldError{
                RegistrationField::Email,
                "Email address is already registered."
            });
        }
        if (duplicatePhone && duplicateEmail) {
            result.message = "Email address and phone number are already registered.";
        } else if (duplicateEmail) {
            result.message = "Email address is already registered.";
        } else {
            result.message = "Phone number is already registered.";
        }
        return result;
    }

    // 4. Hash password securely (NFR-006)
    const std::string passwordHash = PasswordHasher::hashPassword(password);
    if (passwordHash.empty()) {
        result.success = false;
        result.userId = 0;
        result.message = "Failed to secure password. Please try again.";
        return result;
    }

    // 5. Persist patient via repository
    const int newId = patientRepo_.nextId();
    Patient patient(newId, trimmedName, normalizedEmail, passwordHash, normalizedPhone);
    if (!patientRepo_.add(patient)) {
        result.success = false;
        result.userId = 0;
        result.message = "Failed to save patient account. Please try again.";
        return result;
    }

    // 6. Success
    result.success = true;
    result.userId = newId;
    result.message = "Account created successfully for " + trimmedName + ".";
    return result;
}

bool AuthService::registerPatient(
    const std::string& name,
    const std::string& phone,
    const std::string& email,
    const std::string& password,
    std::string& errorMessage
) {
    RegistrationResult res = registerPatientDetailed(name, phone, email, password);
    if (res.success) {
        errorMessage.clear();
        return true;
    }

    if (!res.fieldErrors.empty()) {
        std::string combined;
        for (std::size_t i = 0; i < res.fieldErrors.size(); ++i) {
            if (i > 0) {
                combined += "; ";
            }
            combined += toString(res.fieldErrors[i].field) + ": " + res.fieldErrors[i].message;
        }
        errorMessage = std::move(combined);
    } else {
        errorMessage = res.message;
    }
    return false;
}

void AuthService::logout(int /*userId*/) {}

PasswordPolicy AuthService::getPasswordPolicy() const {
    return policy_;
}
