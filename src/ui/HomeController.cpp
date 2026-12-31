#include "ui/HomeController.h"
#include "ui/PatientRegistrationForm.h"
#include "utils/InputUtils.h"
#include <iostream>

HomeController::HomeController(IAuthService& authService, PortalHandlers handlers)
    : authService_(authService), handlers_(std::move(handlers)) {}

void HomeController::run() {
    while (true) {
        InputUtils::clearConsole();
        renderHomeMenu();
        auto choice = InputUtils::readMenuChoice(
            "Select an option (0-3): ",
            0,
            3,
            [this]() { renderHomeMenu(); }
        );
        if (!choice.has_value() || *choice == 0) {
            InputUtils::clearConsole();
            std::cout << "\nGoodbye.\n";
            return;
        }

        switch (*choice) {
            case 1: handlePortalSelection(UserRole::Patient); break;
            case 2: handlePortalSelection(UserRole::Doctor);  break;
            case 3: handlePortalSelection(UserRole::Admin);   break;
        }

        if (!std::cin) {
            return;
        }
    }
}

void HomeController::renderHomeMenu() const {
    std::cout << "\n"
              << "======================================\n"
              << "      Clinic Booking System\n"
              << "======================================\n"
              << "1. Patient Portal\n"
              << "2. Doctor Portal\n"
              << "3. Admin Portal\n"
              << "0. Exit\n"
              << "--------------------------------------\n";
}

void HomeController::handlePortalSelection(UserRole targetRole) {
    std::optional<SessionUser> user;
    if (targetRole == UserRole::Patient) {
        user = runPatientEntry();
    } else {
        user = promptLogin(targetRole);
    }

    if (!user.has_value()) {
        return;
    }

    if (user->role != targetRole) {
        authService_.logout(user->userId);
        std::cout << "\nAccess denied: insufficient permissions for "
                  << toString(targetRole) << ".\n";
        InputUtils::pauseForContinue();
        return;
    }

    dispatchToPortal(*user);
    authService_.logout(user->userId);
    InputUtils::pauseForContinue();
}

std::optional<SessionUser> HomeController::runPatientEntry() {
    const auto renderPatientMenu = []() {
        std::cout << "\n--- Patient Portal ---\n"
                  << "1. Register\n"
                  << "2. Login\n"
                  << "0. Back to Home\n";
    };

    while (true) {
        InputUtils::clearConsole();
        renderPatientMenu();

        auto choice = InputUtils::readMenuChoice("Select (0-2): ", 0, 2, renderPatientMenu);
        if (!choice.has_value() || *choice == 0) {
            return std::nullopt;
        }

        if (*choice == 1) {
            promptPatientRegistration();
            if (!std::cin) {
                return std::nullopt;
            }
        } else if (*choice == 2) {
            auto user = promptLogin(UserRole::Patient);
            if (user.has_value()) {
                return user;
            }
            if (!std::cin) {
                return std::nullopt;
            }
        }
    }
}

std::optional<SessionUser> HomeController::promptLogin(UserRole expectedRole) {
    InputUtils::clearConsole();
    std::cout << "\n--- " << toString(expectedRole) << " Login ---\n";

    int failedAttempts = 0;
    while (failedAttempts < MAX_LOGIN_ATTEMPTS) {
        auto identifier = InputUtils::readLine("Email or phone (or '0' to cancel): ");
        if (!identifier.has_value() || *identifier == "0") {
            return std::nullopt;
        }
        auto password = InputUtils::readPassword("Password: ");
        if (!password.has_value()) {
            return std::nullopt;
        }

        const bool missingIdentifier = identifier->empty();
        const bool missingPassword = password->empty();
        if (missingIdentifier || missingPassword) {
            if (InputUtils::clearConsole()) {
                std::cout << "\n--- " << toString(expectedRole) << " Login ---\n";
            }
            if (missingIdentifier) {
                std::cout << "[INVALID] Email/Phone: Email or phone number is required.\n";
            }
            if (missingPassword) {
                std::cout << "[INVALID] Password: Password is required.\n";
            }
            continue;
        }

        auto user = authService_.authenticate(*identifier, *password);
        if (!user.has_value()) {
            ++failedAttempts;
            if (InputUtils::clearConsole()) {
                std::cout << "\n--- " << toString(expectedRole) << " Login ---\n";
            }
            std::cout << "Invalid credentials. Please check your email/phone and password."
                      << " Attempts left: " << (MAX_LOGIN_ATTEMPTS - failedAttempts) << "\n";
            continue;
        }

        if (user->role != expectedRole) {
            authService_.logout(user->userId);
            std::cout << "Access denied: your account is not authorized for "
                      << toString(expectedRole) << ".\n";
            InputUtils::pauseForContinue();
            return std::nullopt;
        }

        InputUtils::clearConsole();
        std::cout << "\nWelcome, " << user->name << ".\n";
        return user;
    }

    std::cout << "Too many failed attempts. Returning to Home.\n";
    InputUtils::pauseForContinue();
    return std::nullopt;
}

bool HomeController::promptPatientRegistration() {
    PatientRegistrationForm form(authService_);
    return form.run();
}

void HomeController::dispatchToPortal(const SessionUser& user) {
    switch (user.role) {
        case UserRole::Patient:
            if (handlers_.openPatientPortal) handlers_.openPatientPortal(user);
            else std::cout << "[Stub] Patient Portal not connected yet.\n";
            break;
        case UserRole::Doctor:
            if (handlers_.openDoctorPortal) handlers_.openDoctorPortal(user);
            else std::cout << "[Stub] Doctor Portal not connected yet.\n";
            break;
        case UserRole::Admin:
            if (handlers_.openAdminPortal) handlers_.openAdminPortal(user);
            else std::cout << "[Stub] Admin Portal not connected yet.\n";
            break;
    }
}