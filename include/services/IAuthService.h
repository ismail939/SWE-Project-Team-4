#pragma once
#include "services/RegistrationTypes.h"
#include "utils/PortalTypes.h"
#include <optional>
#include <string>

class IAuthService {
public:
    virtual ~IAuthService() = default;

    virtual std::optional<SessionUser> authenticate(
        const std::string& email,
        const std::string& password
    ) = 0;

    virtual bool registerPatient(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password,
        std::string& errorMessage
    ) = 0;

    virtual void logout(int userId) = 0;

    virtual RegistrationResult registerPatientDetailed(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password
    ) {
        RegistrationResult res;
        std::string err;
        res.success = registerPatient(name, phone, email, password, err);
        res.message = res.success ? "Account created successfully." : err;
        return res;
    }

    virtual PasswordPolicy getPasswordPolicy() const {
        return PasswordPolicy{};
    }
};