#pragma once

#include "services/IAuthService.h"
#include "services/RegistrationTypes.h"
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class PatientRegistrationForm {
public:
    explicit PatientRegistrationForm(
        IAuthService& authService,
        std::istream& in = std::cin,
        std::ostream& out = std::cout
    );

    bool run();

private:
    IAuthService& authService_;
    std::istream& in_;
    std::ostream& out_;

    std::optional<std::string> promptRawLine(const std::string& prompt);
    void renderHeader(const PasswordPolicy& policy) const;
    void renderStepState(
        const PasswordPolicy& policy,
        const std::vector<std::pair<RegistrationField, std::string>>& completedFields,
        const std::optional<FieldError>& currentError
    ) const;
};
