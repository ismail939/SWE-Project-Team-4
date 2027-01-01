#include "repositories/CsvPatientRepository.h"
#include "repositories/CsvDoctorRepository.h"
#include "repositories/CsvSpecialityRepository.h"
#include "repositories/CsvScheduleRepository.h"
#include "services/AuthService.h"
#include "ui/HomeController.h"
#include "ui/AdminPortal.h"
#include "utils/InputUtils.h"
#include <iostream>
#include <utility>

int main() {
    CsvPatientRepository patientRepository("data/patients.csv");
    CsvDoctorRepository doctorRepository("data/doctors.csv");
    AuthService authService(patientRepository, PasswordPolicy{}, &doctorRepository);

    PortalHandlers handlers;
    handlers.openPatientPortal = [](const SessionUser& user) {
        const auto renderDashboard = [&]() {
            std::cout << "\n"
                      << "======================================\n"
                      << "         Patient Dashboard\n"
                      << "======================================\n"
                      << "Welcome, " << user.name << " (" << user.email << ")\n"
                      << "--------------------------------------\n"
                      << "Appointments features coming soon.\n"
                      << "0. Logout\n"
                      << "--------------------------------------\n";
        };

        while (true) {
            InputUtils::clearConsole();
            renderDashboard();
            auto choice = InputUtils::readMenuChoice(
                "Select (0 to logout): ",
                0,
                0,
                renderDashboard
            );
            if (!choice.has_value() || *choice == 0) {
                std::cout << "\nLogged out successfully.\n";
                InputUtils::pauseForContinue();
                return;
            }
        }
    };
    handlers.openDoctorPortal = [](const SessionUser& user) {
        std::cout << "\n[Doctor Portal] Logged in as " << user.name
                  << " (" << user.email << ").\n";
        InputUtils::pauseForContinue();
    };
    handlers.openAdminPortal = [&doctorRepository](const SessionUser& user) {
        CsvSpecialityRepository specialityRepository("data/specialities.csv");
        CsvScheduleRepository scheduleRepository("data/schedules.csv");
        AdminPortal adminPortal(
            doctorRepository,
            user,
            std::cin,
            std::cout,
            &specialityRepository,
            &scheduleRepository
        );
        adminPortal.run();
    };

    HomeController homeController(authService, std::move(handlers));
    homeController.run();
    return 0;
}
