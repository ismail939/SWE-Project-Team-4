#pragma once

#include "services/RegistrationTypes.h"

#include <optional>
#include <string>
#include <vector>

class RegistrationValidator {
public:
    static std::string trim(const std::string& raw);
    static std::string normalizeEmail(const std::string& raw);
    static std::string normalizePhone(const std::string& raw);

    static std::optional<FieldError> validateName(const std::string& name);
    static std::optional<FieldError> validatePhone(const std::string& phone);
    static std::optional<FieldError> validateEmail(const std::string& email);
    static std::optional<FieldError> validatePassword(
        const std::string& password,
        const PasswordPolicy& policy = PasswordPolicy{}
    );

    static std::vector<FieldError> validate(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password,
        const PasswordPolicy& policy = PasswordPolicy{}
    );
};
