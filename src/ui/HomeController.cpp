#include "ui/HomeController.h"
#include "utils/InputUtils.h"
#include <iostream>

HomeController::HomeController(IAuthService& authService, PortalHandlers handlers)
    : authService_(authService), handlers_(std::move(handlers)) {}

void HomeController::run() {
    while (true) {
        renderHomeMenu();
        auto choice = InputUtils::readMenuChoice("Select an option (0-3): ", 0, 3);
        if (!choice.has_value() || *choice == 0) {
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
        return;
    }

    dispatchToPortal(*user);
    authService_.logout(user->userId);
}

std::optional<SessionUser> HomeController::runPatientEntry() {
    while (true) {
        std::cout << "\n--- Patient Portal ---\n"
                  << "1. Register\n"
                  << "2. Login\n"
                  << "0. Back to Home\n";

        auto choice = InputUtils::readMenuChoice("Select (0-2): ", 0, 2);
        if (!choice.has_value() || *choice == 0) {
            return std::nullopt;
        }

        if (*choice == 1) {
            promptPatientRegistration();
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
    std::cout << "\n--- " << toString(expectedRole) << " Login ---\n";

    for (int attempt = 1; attempt <= MAX_LOGIN_ATTEMPTS; ++attempt) {
        auto email = InputUtils::readLine("Email (or '0' to cancel): ");
        if (!email.has_value() || *email == "0") {
            return std::nullopt;
        }
        auto password = InputUtils::readLine("Password: ");
        if (!password.has_value()) {
            return std::nullopt;
        }

        if (email->empty() || password->empty()) {
            std::cout << "Email and password are required.\n";
            continue;
        }

        auto user = authService_.authenticate(*email, *password);
        if (!user.has_value()) {
            std::cout << "Invalid credentials. Attempts left: "
                      << (MAX_LOGIN_ATTEMPTS - attempt) << "\n";
            continue;
        }

        if (user->role != expectedRole) {
            authService_.logout(user->userId);
            std::cout << "Access denied: your account is not authorized for "
                      << toString(expectedRole) << ".\n";
            return std::nullopt;
        }

        std::cout << "\nWelcome, " << user->name << ".\n";
        return user;
    }

    std::cout << "Too many failed attempts. Returning to Home.\n";
    return std::nullopt;
}

bool HomeController::promptPatientRegistration() {
    std::cout << "\n--- Patient Registration ---\n";
    auto name = InputUtils::readLine("Full name (or '0' to cancel): ");
    if (!name.has_value() || *name == "0") return false;
    auto phone = InputUtils::readLine("Phone: ");
    if (!phone.has_value()) return false;
    auto email = InputUtils::readLine("Email: ");
    if (!email.has_value()) return false;
    auto password = InputUtils::readLine("Password: ");
    if (!password.has_value()) return false;

    if (name->empty() || phone->empty() || email->empty() || password->empty()) {
        std::cout << "All fields are required.\n";
        return false;
    }

    std::string err;
    if (!authService_.registerPatient(*name, *phone, *email, *password, err)) {
        std::cout << "Registration failed: " << err << "\n";
        return false;
    }

    std::cout << "Account created. Please log in to continue.\n";
    return true;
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