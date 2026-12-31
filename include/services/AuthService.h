#pragma once

#include "repositories/IPatientRepository.h"
#include "repositories/IDoctorRepository.h"
#include "services/IAuthService.h"
#include "services/RegistrationTypes.h"

#include <optional>
#include <string>

class AuthService : public IAuthService {
public:
    explicit AuthService(
        IPatientRepository& patientRepo,
        PasswordPolicy policy = PasswordPolicy{},
        IDoctorRepository* doctorRepo = nullptr
    );
    AuthService(IPatientRepository& patientRepo, IDoctorRepository* doctorRepo);

    std::optional<SessionUser> authenticate(
        const std::string& identifier,
        const std::string& password
    ) override;

    bool registerPatient(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password,
        std::string& errorMessage
    ) override;

    RegistrationResult registerPatientDetailed(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password
    ) override;

    void logout(int userId) override;

    PasswordPolicy getPasswordPolicy() const override;

private:
    IPatientRepository& patientRepo_;
    PasswordPolicy policy_;
    IDoctorRepository* doctorRepo_;
};

using AuthenticationService = AuthService;
