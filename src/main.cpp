#include "repositories/CsvPatientRepository.h"
#include "services/AuthService.h"
#include "ui/HomeController.h"
#include <iostream>
#include <utility>

int main() {
    CsvPatientRepository patientRepository("data/patients.csv");
    AuthService authService(patientRepository);

    PortalHandlers handlers;
    handlers.openPatientPortal = [](const SessionUser& user) {
        std::cout << "\n[Patient Portal] Logged in as " << user.name
                  << " (" << user.email << ").\n";
    };
    handlers.openDoctorPortal = [](const SessionUser& user) {
        std::cout << "\n[Doctor Portal] Logged in as " << user.name
                  << " (" << user.email << ").\n";
    };
    handlers.openAdminPortal = [](const SessionUser& user) {
        std::cout << "\n[Admin Portal] Logged in as " << user.name
                  << " (" << user.email << ").\n";
    };

    HomeController homeController(authService, std::move(handlers));
    homeController.run();
    return 0;
}
