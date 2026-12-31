#include "ui/PatientRegistrationForm.h"
#include "services/RegistrationValidator.h"
#include "utils/InputUtils.h"
#include <utility>
#include <vector>

PatientRegistrationForm::PatientRegistrationForm(
    IAuthService& authService,
    std::istream& in,
    std::ostream& out
)
    : authService_(authService), in_(in), out_(out) {}

std::optional<std::string> PatientRegistrationForm::promptRawLine(const std::string& prompt) {
    out_ << prompt << std::flush;
    std::string line;
    if (!std::getline(in_, line)) {
        return std::nullopt;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return line;
}

void PatientRegistrationForm::renderHeader(const PasswordPolicy& policy) const {
    out_ << "--- Patient Registration ---\n";
    out_ << "Enter '0' at any prompt to cancel.\n";
    out_ << "Password rules: " << policy.describe() << "\n";
}

void PatientRegistrationForm::renderStepState(
    const PasswordPolicy& policy,
    const std::vector<std::pair<RegistrationField, std::string>>& completedFields,
    const std::optional<FieldError>& currentError
) const {
    if (InputUtils::clearConsole(out_)) {
        renderHeader(policy);
        if (!completedFields.empty()) {
            out_ << "\n";
            for (const auto& entry : completedFields) {
                out_ << "[OK]      " << toString(entry.first) << ": " << entry.second << "\n";
            }
        }
        if (currentError.has_value()) {
            out_ << "\n[INVALID] " << toString(currentError->field)
                 << ": " << currentError->message << "\n"
                 << "Please re-enter.\n";
        }
        out_ << "\n";
    } else if (currentError.has_value()) {
        out_ << "[INVALID] " << toString(currentError->field)
             << ": " << currentError->message << "\n"
             << "Please re-enter.\n";
    }
}

bool PatientRegistrationForm::run() {
    const PasswordPolicy policy = authService_.getPasswordPolicy();
    std::vector<std::pair<RegistrationField, std::string>> completedFields;

    if (InputUtils::clearConsole(out_)) {
        renderHeader(policy);
        out_ << "\n";
    } else {
        out_ << "\n";
        renderHeader(policy);
    }

    // 1. Full Name (validate immediately, re-prompt on invalid)
    std::string name;
    while (true) {
        auto rawName = promptRawLine("Full name (or '0' to cancel): ");
        if (!rawName.has_value()) {
            return false;
        }
        name = InputUtils::trim(*rawName);
        if (name == "0") {
            out_ << "Registration cancelled.\n";
            return false;
        }
        if (auto err = RegistrationValidator::validateName(name)) {
            renderStepState(policy, completedFields, err);
            continue;
        }
        completedFields.emplace_back(RegistrationField::Name, name);
        renderStepState(policy, completedFields, std::nullopt);
        break;
    }

    // 2. Phone Number (Egyptian mobile validation immediately, re-prompt on invalid)
    std::string phone;
    while (true) {
        auto rawPhone = promptRawLine("Phone (Egyptian, e.g., 01012345678, or '0' to cancel): ");
        if (!rawPhone.has_value()) {
            return false;
        }
        phone = InputUtils::trim(*rawPhone);
        if (phone == "0") {
            out_ << "Registration cancelled.\n";
            return false;
        }
        if (auto err = RegistrationValidator::validatePhone(phone)) {
            renderStepState(policy, completedFields, err);
            continue;
        }
        completedFields.emplace_back(RegistrationField::Phone, phone);
        renderStepState(policy, completedFields, std::nullopt);
        break;
    }

    // 3. Email Address (validate immediately, re-prompt on invalid)
    std::string email;
    while (true) {
        auto rawEmail = promptRawLine("Email (or '0' to cancel): ");
        if (!rawEmail.has_value()) {
            return false;
        }
        email = InputUtils::trim(*rawEmail);
        if (email == "0") {
            out_ << "Registration cancelled.\n";
            return false;
        }
        if (auto err = RegistrationValidator::validateEmail(email)) {
            renderStepState(policy, completedFields, err);
            continue;
        }
        completedFields.emplace_back(RegistrationField::Email, email);
        renderStepState(policy, completedFields, std::nullopt);
        break;
    }

    // 4. Password (validate against policy immediately, re-prompt on invalid, never echo)
    std::string password;
    while (true) {
        auto rawPassword = InputUtils::readPassword("Password (or '0' to cancel): ", in_, out_);
        if (!rawPassword.has_value()) {
            return false;
        }
        if (*rawPassword == "0") {
            out_ << "Registration cancelled.\n";
            return false;
        }
        if (auto err = RegistrationValidator::validatePassword(*rawPassword, policy)) {
            renderStepState(policy, completedFields, err);
            continue;
        }
        password = *rawPassword;
        completedFields.emplace_back(RegistrationField::Password, "********");
        renderStepState(policy, completedFields, std::nullopt);
        break;
    }

    // 5. Confirm Password (re-enter password to verify match, never echo)
    while (true) {
        auto rawConfirm = InputUtils::readPassword("Confirm password (or '0' to cancel): ", in_, out_);
        if (!rawConfirm.has_value()) {
            return false;
        }
        if (*rawConfirm == "0") {
            out_ << "Registration cancelled.\n";
            return false;
        }
        if (rawConfirm->empty()) {
            renderStepState(policy, completedFields, FieldError{
                RegistrationField::ConfirmPassword,
                "Please re-enter your password to confirm."
            });
            continue;
        }
        if (*rawConfirm != password) {
            renderStepState(policy, completedFields, FieldError{
                RegistrationField::ConfirmPassword,
                "Passwords do not match."
            });
            continue;
        }
        break;
    }

    // 6. Submit validated registration to AuthService
    const RegistrationResult result =
        authService_.registerPatientDetailed(name, phone, email, password);

    if (!result.success) {
        if (InputUtils::clearConsole(out_)) {
            out_ << "--- Patient Registration ---\n";
        }
        const std::string message = result.message.empty()
            ? "Unable to complete registration."
            : result.message;
        out_ << "\nRegistration failed: " << message << "\n";
        for (const auto& fieldError : result.fieldErrors) {
            out_ << "[INVALID] " << toString(fieldError.field)
                 << ": " << fieldError.message << "\n";
        }
        InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
        return false;
    }

    if (InputUtils::clearConsole(out_)) {
        out_ << "--- Patient Registration ---\n";
    }
    out_ << "\nRegistration successful! Account created for " << name;
    if (result.userId > 0) {
        out_ << " (ID: " << result.userId << ")";
    }
    out_ << ". Please log in to continue.\n";
    InputUtils::pauseForContinue("\nPress Enter to continue...", in_, out_);
    return true;
}
