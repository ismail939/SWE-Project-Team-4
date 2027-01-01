#include "repositories/CsvPatientRepository.h"
#include "repositories/CsvDoctorRepository.h"
#include "repositories/CsvSpecialityRepository.h"
#include "repositories/CsvScheduleRepository.h"
#include "services/AuthService.h"
#include "ui/HomeController.h"
#include "ui/AdminPortal.h"
#include "ui/PatientPortal.h"
#include "utils/InputUtils.h"
#include <iostream>
#include <utility>

int main() {
    CsvPatientRepository patientRepository("data/patients.csv");
    CsvDoctorRepository doctorRepository("data/doctors.csv");
    AuthService authService(patientRepository, PasswordPolicy{}, &doctorRepository);

    PortalHandlers handlers;
    handlers.openPatientPortal = [&doctorRepository](const SessionUser& user) {
        CsvSpecialityRepository specialityRepository("data/specialities.csv");
        CsvScheduleRepository scheduleRepository("data/schedules.csv");
        PatientPortal patientPortal(
            user,
            specialityRepository,
            doctorRepository,
            &scheduleRepository,
            std::cin,
            std::cout
        );
        patientPortal.run();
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