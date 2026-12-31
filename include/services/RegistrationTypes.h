#pragma once

#include <cstddef>
#include <string>
#include <vector>

enum class RegistrationField {
    Name,
    Phone,
    Email,
    Password,
    ConfirmPassword
};

inline std::string toString(RegistrationField field) {
    switch (field) {
        case RegistrationField::Name:            return "Full Name";
        case RegistrationField::Phone:           return "Phone Number";
        case RegistrationField::Email:           return "Email Address";
        case RegistrationField::Password:        return "Password";
        case RegistrationField::ConfirmPassword: return "Confirm Password";
    }
    return "Unknown Field";
}

struct FieldError {
    RegistrationField field;
    std::string message;
};

struct RegistrationResult {
    bool success = false;
    int userId = 0;
    std::string message;
    std::vector<FieldError> fieldErrors;
};

struct PasswordPolicy {
    std::size_t minLength = 8;
    std::size_t maxLength = 128;
    bool requireUppercase = true;
    bool requireLowercase = true;
    bool requireDigit = true;
    bool requireSpecial = true; // std::ispunct
    bool allowWhitespace = false;

    std::string describe() const {
        std::vector<std::string> rules;
        if (minLength > 0 && maxLength > 0) {
            rules.push_back(std::to_string(minLength) + "-" +
                            std::to_string(maxLength) + " characters");
        } else if (minLength > 0) {
            rules.push_back("at least " + std::to_string(minLength) + " characters");
        } else if (maxLength > 0) {
            rules.push_back("at most " + std::to_string(maxLength) + " characters");
        }
        if (requireUppercase) {
            rules.push_back("at least one uppercase letter");
        }
        if (requireLowercase) {
            rules.push_back("at least one lowercase letter");
        }
        if (requireDigit) {
            rules.push_back("at least one digit");
        }
        if (requireSpecial) {
            rules.push_back("at least one special character");
        }
        if (!allowWhitespace) {
            rules.push_back("no whitespace");
        }

        std::string result;
        for (std::size_t i = 0; i < rules.size(); ++i) {
            if (i > 0) {
                result += ", ";
            }
            result += rules[i];
        }
        return result;
    }
};
