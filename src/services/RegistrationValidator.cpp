#include "services/RegistrationValidator.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace {

bool isAsciiAlpha(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool isAsciiDigit(char c) {
    return c >= '0' && c <= '9';
}

bool isAsciiAlnum(char c) {
    return isAsciiAlpha(c) || isAsciiDigit(c);
}

bool isEgyptianMobileOperatorDigit(char c) {
    return c == '0' || c == '1' || c == '2' || c == '5';
}

bool allAsciiDigitsFrom(const std::string& s, std::size_t startPos) {
    for (std::size_t i = startPos; i < s.size(); ++i) {
        if (!isAsciiDigit(s[i])) {
            return false;
        }
    }
    return true;
}

bool isValidEgyptianMobileCompact(const std::string& compact) {
    // Local Egyptian mobile: 01[0125]XXXXXXXX (11 digits)
    if (compact.size() == 11 &&
        compact[0] == '0' &&
        compact[1] == '1' &&
        isEgyptianMobileOperatorDigit(compact[2]) &&
        allAsciiDigitsFrom(compact, 3)) {
        return true;
    }

    // International +20 format: +201[0125]XXXXXXXX (13 chars)
    if (compact.size() == 13 &&
        compact.compare(0, 4, "+201") == 0 &&
        isEgyptianMobileOperatorDigit(compact[4]) &&
        allAsciiDigitsFrom(compact, 5)) {
        return true;
    }

    // International 0020 format: 00201[0125]XXXXXXXX (14 chars)
    if (compact.size() == 14 &&
        compact.compare(0, 5, "00201") == 0 &&
        isEgyptianMobileOperatorDigit(compact[5]) &&
        allAsciiDigitsFrom(compact, 6)) {
        return true;
    }

    return false;
}

bool isValidEmailLocalChar(char c) {
    return isAsciiAlnum(c) || c == '.' || c == '_' || c == '%' || c == '+' || c == '-';
}

bool isValidDomainLabelChar(char c) {
    return isAsciiAlnum(c) || c == '-';
}

} // namespace

std::string RegistrationValidator::trim(const std::string& raw) {
    auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
    auto start = std::find_if(raw.begin(), raw.end(), isNotSpace);
    if (start == raw.end()) {
        return "";
    }
    auto end = std::find_if(raw.rbegin(), raw.rend(), isNotSpace).base();
    return std::string(start, end);
}

std::string RegistrationValidator::normalizeEmail(const std::string& raw) {
    std::string trimmed = trim(raw);
    std::string out;
    out.reserve(trimmed.size());
    for (char c : trimmed) {
        if (c >= 'A' && c <= 'Z') {
            out.push_back(static_cast<char>(c - 'A' + 'a'));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string RegistrationValidator::normalizePhone(const std::string& raw) {
    std::string trimmed = trim(raw);
    std::string out;
    out.reserve(trimmed.size());
    for (unsigned char ch : trimmed) {
        if (std::isspace(ch) || ch == '-' || ch == '(' || ch == ')') {
            continue;
        }
        out.push_back(static_cast<char>(ch));
    }

    // Canonicalize valid Egyptian international formats (+201X... / 00201X...) to 01X...
    if (out.size() == 13 &&
        out.compare(0, 4, "+201") == 0 &&
        isEgyptianMobileOperatorDigit(out[4]) &&
        allAsciiDigitsFrom(out, 5)) {
        return "0" + out.substr(3);
    }
    if (out.size() == 14 &&
        out.compare(0, 5, "00201") == 0 &&
        isEgyptianMobileOperatorDigit(out[5]) &&
        allAsciiDigitsFrom(out, 6)) {
        return "0" + out.substr(4);
    }

    return out;
}

std::optional<FieldError> RegistrationValidator::validateName(const std::string& name) {
    std::string trimmed = trim(name);
    if (trimmed.empty()) {
        return FieldError{RegistrationField::Name, "Full name is required."};
    }
    if (trimmed.size() < 2 || trimmed.size() > 100) {
        return FieldError{
            RegistrationField::Name,
            "Full name must be between 2 and 100 characters."
        };
    }

    bool hasLetter = false;
    for (char c : trimmed) {
        if (isAsciiAlpha(c)) {
            hasLetter = true;
        } else if (c == ' ' || c == '\'' || c == '-' || c == '.') {
            continue;
        } else {
            return FieldError{
                RegistrationField::Name,
                "Full name may only contain letters, spaces, hyphens, apostrophes, and periods."
            };
        }
    }

    if (!hasLetter) {
        return FieldError{
            RegistrationField::Name,
            "Full name must contain at least one letter."
        };
    }

    return std::nullopt;
}

std::optional<FieldError> RegistrationValidator::validatePhone(const std::string& phone) {
    std::string trimmed = trim(phone);
    if (trimmed.empty()) {
        return FieldError{RegistrationField::Phone, "Phone number is required."};
    }

    std::string compact;
    compact.reserve(trimmed.size());
    for (std::size_t i = 0; i < trimmed.size(); ++i) {
        char c = trimmed[i];
        if (isAsciiDigit(c)) {
            compact.push_back(c);
        } else if (c == '+') {
            if (i != 0) {
                return FieldError{
                    RegistrationField::Phone,
                    "Phone number may only have '+' at the beginning."
                };
            }
            compact.push_back(c);
        } else if (c == '-' || c == '(' || c == ')' || c == ' ') {
            continue;
        } else {
            return FieldError{
                RegistrationField::Phone,
                "Phone number may only contain digits, spaces, '-', '()', and an optional leading '+'."
            };
        }
    }

    if (!isValidEgyptianMobileCompact(compact)) {
        return FieldError{
            RegistrationField::Phone,
            "Phone number must be a valid Egyptian mobile number "
            "(11 digits starting with 010, 011, 012, or 015, or +20/0020 equivalent, e.g., 01012345678 or +201012345678)."
        };
    }

    return std::nullopt;
}

std::optional<FieldError> RegistrationValidator::validateEmail(const std::string& email) {
    std::string trimmed = trim(email);
    if (trimmed.empty()) {
        return FieldError{RegistrationField::Email, "Email address is required."};
    }
    if (trimmed.size() > 254) {
        return FieldError{
            RegistrationField::Email,
            "Email address must not exceed 254 characters."
        };
    }

    for (unsigned char uc : trimmed) {
        if (std::isspace(uc)) {
            return FieldError{
                RegistrationField::Email,
                "Email address must not contain whitespace."
            };
        }
    }

    const std::size_t atPos = trimmed.find('@');
    if (atPos == std::string::npos || trimmed.find('@', atPos + 1) != std::string::npos) {
        return FieldError{
            RegistrationField::Email,
            "Email address must contain exactly one '@' (e.g., name@example.com)."
        };
    }

    const std::string local = trimmed.substr(0, atPos);
    const std::string domain = trimmed.substr(atPos + 1);

    if (local.empty() || local.size() > 64) {
        return FieldError{
            RegistrationField::Email,
            "Email local part before '@' must be between 1 and 64 characters."
        };
    }
    if (local.front() == '.' || local.back() == '.' || local.find("..") != std::string::npos) {
        return FieldError{
            RegistrationField::Email,
            "Email local part must not start or end with '.' or contain consecutive dots."
        };
    }
    for (char c : local) {
        if (!isValidEmailLocalChar(c)) {
            return FieldError{
                RegistrationField::Email,
                "Email local part contains invalid characters."
            };
        }
    }

    if (domain.empty() || domain.find('.') == std::string::npos) {
        return FieldError{
            RegistrationField::Email,
            "Email domain must include a valid domain and top-level domain (e.g., example.com)."
        };
    }

    std::vector<std::string> labels;
    std::size_t start = 0;
    while (true) {
        std::size_t dotPos = domain.find('.', start);
        if (dotPos == std::string::npos) {
            labels.push_back(domain.substr(start));
            break;
        }
        labels.push_back(domain.substr(start, dotPos - start));
        start = dotPos + 1;
    }

    if (labels.size() < 2) {
        return FieldError{
            RegistrationField::Email,
            "Email domain must contain at least one '.'."
        };
    }

    for (const auto& label : labels) {
        if (label.empty() || label.size() > 63) {
            return FieldError{
                RegistrationField::Email,
                "Each email domain label must be between 1 and 63 characters."
            };
        }
        if (label.front() == '-' || label.back() == '-') {
            return FieldError{
                RegistrationField::Email,
                "Email domain labels must not start or end with '-'."
            };
        }
        for (char c : label) {
            if (!isValidDomainLabelChar(c)) {
                return FieldError{
                    RegistrationField::Email,
                    "Email domain contains invalid characters."
                };
            }
        }
    }

    const std::string& tld = labels.back();
    if (tld.size() < 2) {
        return FieldError{
            RegistrationField::Email,
            "Email top-level domain must be at least 2 letters."
        };
    }
    for (char c : tld) {
        if (!isAsciiAlpha(c)) {
            return FieldError{
                RegistrationField::Email,
                "Email top-level domain must contain only letters."
            };
        }
    }

    return std::nullopt;
}

std::optional<FieldError> RegistrationValidator::validatePassword(
    const std::string& password,
    const PasswordPolicy& policy
) {
    if (password.empty()) {
        return FieldError{RegistrationField::Password, "Password is required."};
    }

    bool allWhitespace = true;
    bool hasUpper = false;
    bool hasLower = false;
    bool hasDigit = false;
    bool hasSpecial = false;
    bool hasWhitespace = false;

    for (char c : password) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (!std::isspace(uc)) {
            allWhitespace = false;
        } else {
            hasWhitespace = true;
        }
        if (c >= 'A' && c <= 'Z') {
            hasUpper = true;
        } else if (c >= 'a' && c <= 'z') {
            hasLower = true;
        } else if (c >= '0' && c <= '9') {
            hasDigit = true;
        } else if (std::ispunct(uc) != 0) {
            hasSpecial = true;
        }
    }

    if (allWhitespace) {
        return FieldError{
            RegistrationField::Password,
            "Password cannot be blank or whitespace only."
        };
    }

    std::vector<std::string> failures;
    if (policy.minLength > 0 && password.size() < policy.minLength) {
        failures.push_back("be at least " + std::to_string(policy.minLength) + " characters");
    }
    if (policy.maxLength > 0 && password.size() > policy.maxLength) {
        failures.push_back("be at most " + std::to_string(policy.maxLength) + " characters");
    }
    if (policy.requireUppercase && !hasUpper) {
        failures.push_back("include at least one uppercase letter");
    }
    if (policy.requireLowercase && !hasLower) {
        failures.push_back("include at least one lowercase letter");
    }
    if (policy.requireDigit && !hasDigit) {
        failures.push_back("include at least one digit");
    }
    if (policy.requireSpecial && !hasSpecial) {
        failures.push_back("include at least one special character");
    }
    if (!policy.allowWhitespace && hasWhitespace) {
        failures.push_back("not contain whitespace");
    }

    if (!failures.empty()) {
        std::string msg = "Password must ";
        for (std::size_t i = 0; i < failures.size(); ++i) {
            if (i > 0) {
                msg += ", ";
            }
            msg += failures[i];
        }
        msg += ".";
        return FieldError{RegistrationField::Password, msg};
    }

    return std::nullopt;
}

std::vector<FieldError> RegistrationValidator::validate(
    const std::string& name,
    const std::string& phone,
    const std::string& email,
    const std::string& password,
    const PasswordPolicy& policy
) {
    std::vector<FieldError> errors;
    if (auto err = validateName(name)) {
        errors.push_back(*err);
    }
    if (auto err = validatePhone(phone)) {
        errors.push_back(*err);
    }
    if (auto err = validateEmail(email)) {
        errors.push_back(*err);
    }
    if (auto err = validatePassword(password, policy)) {
        errors.push_back(*err);
    }
    return errors;
}
