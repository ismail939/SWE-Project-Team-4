#include "models/Doctor.h"
#include "repositories/CsvDoctorRepository.h"
#include "repositories/CsvPatientRepository.h"
#include "services/AuthService.h"
#include "ui/AdminPortal.h"
#include "utils/PasswordHasher.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

namespace {

int g_tests_run = 0;
int g_tests_passed = 0;

void expect(bool condition, const std::string& description) {
    if (!condition) {
        throw std::runtime_error(description);
    }
}

#define EXPECT_TRUE(cond) expect(static_cast<bool>(cond), "Expected true: " #cond)
#define EXPECT_FALSE(cond) expect(!static_cast<bool>(cond), "Expected false: " #cond)
#define EXPECT_CONTAINS(text, needle) \
    expect((text).find(needle) != std::string::npos, \
           std::string("Missing output: ") + (needle))

struct TempDirGuard {
    fs::path dir;

    TempDirGuard() {
        static std::atomic<unsigned long long> counter{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() /
              ("clinic_admin_doctor_test_" + std::to_string(now) + "_" +
               std::to_string(++counter));
        fs::create_directories(dir);
    }

    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

void runTest(const std::string& name, void (*test)()) {
    ++g_tests_run;
    try {
        test();
        ++g_tests_passed;
        std::cout << "[PASS] " << name << "\n";
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << name << ": " << error.what() << "\n";
    }
}

SessionUser adminUser() {
    return SessionUser{3, "Clinic Admin", "admin@clinic.com", UserRole::Admin};
}

void testAddDoctorThroughAdminPortal() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    std::istringstream input(
        "2\n"
        "Dr. Sara\n"
        "Cardiology\n"
        "500\n"
        "sara@clinic.com\n"
        "01012345678\n"
        "Doctor123!\n"
        "0\n"
    );
    std::ostringstream output;

    AdminPortal portal(repo, adminUser(), input, output);
    portal.run();

    EXPECT_CONTAINS(output.str(), "[SUCCESS] Doctor added");
    const auto doctors = repo.getAll();
    EXPECT_TRUE(doctors.size() == 1);
    EXPECT_TRUE(doctors[0].getName() == "Dr. Sara");
    EXPECT_TRUE(doctors[0].getSpeciality() == "Cardiology");
    EXPECT_TRUE(doctors[0].getConsultationFee() == 500.0);
    EXPECT_TRUE(doctors[0].getEmail() == "sara@clinic.com");
    EXPECT_TRUE(doctors[0].getPhone() == "01012345678");
    EXPECT_TRUE(doctors[0].isActive());

    const auto activeCardiology = repo.getBySpeciality("Cardiology");
    EXPECT_TRUE(activeCardiology.size() == 1);
}

void testEditDoctorThroughAdminPortal() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    repo.add(Doctor(1, "Dr. Sara", "Cardiology", 500.0,
                   "sara@clinic.com", "01012345678", hash, true));

    std::istringstream input(
        "3\n"
        "1\n"
        "Dr. Sara Ali\n"
        "Neurology\n"
        "650\n"
        "sara.ali@clinic.com\n"
        "01012345679\n"
        "2\n"
        "0\n"
        "weak\n"
        "NewDoctor123!\n"
        "0\n"
    );
    std::ostringstream output;

    AdminPortal portal(repo, adminUser(), input, output);
    portal.run();

    EXPECT_CONTAINS(output.str(), "[INVALID] Password:");
    EXPECT_CONTAINS(output.str(), "Please enter a valid password.");
    EXPECT_CONTAINS(output.str(), "[INVALID] Active status must be 1 or 0.");
    EXPECT_CONTAINS(output.str(), "[SUCCESS] Doctor information updated");
    const auto doctor = repo.getById(1);
    EXPECT_TRUE(doctor.has_value());
    EXPECT_TRUE(doctor->getName() == "Dr. Sara Ali");
    EXPECT_TRUE(doctor->getSpeciality() == "Neurology");
    EXPECT_TRUE(doctor->getConsultationFee() == 650.0);
    EXPECT_TRUE(doctor->getEmail() == "sara.ali@clinic.com");
    EXPECT_TRUE(doctor->getPhone() == "01012345679");
    EXPECT_FALSE(doctor->isActive());
    EXPECT_TRUE(PasswordHasher::verifyPassword("NewDoctor123!", doctor->getPasswordHash()));
}

void testDeactivateDoctorThroughAdminPortal() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    repo.add(Doctor(1, "Dr. Sara", "Cardiology", 500.0,
                   "sara@clinic.com", "01012345678", hash, true));

    std::istringstream input("4\n1\n0\n");
    std::ostringstream output;

    AdminPortal portal(repo, adminUser(), input, output);
    portal.run();

    EXPECT_CONTAINS(output.str(), "[SUCCESS] Doctor deactivated");
    const auto doctor = repo.getById(1);
    EXPECT_TRUE(doctor.has_value());
    EXPECT_FALSE(doctor->isActive());
    EXPECT_TRUE(repo.getActive().empty());
    EXPECT_TRUE(repo.getBySpeciality("Cardiology").empty());
}

void testRequiredFieldsShowError() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    std::istringstream input(
        "2\n"
        "\n"
        "\n"
        "\n"
        "\n"
        "\n"
        "\n"
        "0\n"
    );
    std::ostringstream output;

    AdminPortal portal(repo, adminUser(), input, output);
    portal.run();

    EXPECT_CONTAINS(output.str(), "[INVALID]");
    EXPECT_CONTAINS(output.str(), "required");
    EXPECT_TRUE(repo.getAll().empty());
}

void testDoctorLoginAndDeactivation() {
    TempDirGuard temp;
    CsvPatientRepository patientRepo((temp.dir / "patients.csv").string());
    CsvDoctorRepository doctorRepo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    EXPECT_TRUE(doctorRepo.add(Doctor(
        1, "Dr. Sara", "Cardiology", 500.0,
        "sara@clinic.com", "01012345678", hash, true
    )));

    AuthService auth(patientRepo, &doctorRepo);
    auto byEmail = auth.authenticate("sara@clinic.com", "Doctor123!");
    EXPECT_TRUE(byEmail.has_value());
    EXPECT_TRUE(byEmail->role == UserRole::Doctor);
    EXPECT_TRUE(byEmail->name == "Dr. Sara");

    auto byPhone = auth.authenticate("01012345678", "Doctor123!");
    EXPECT_TRUE(byPhone.has_value());
    EXPECT_TRUE(byPhone->role == UserRole::Doctor);

    auto doctor = doctorRepo.getById(1);
    EXPECT_TRUE(doctor.has_value());
    doctor->deactivate();
    EXPECT_TRUE(doctorRepo.update(*doctor));

    EXPECT_FALSE(auth.authenticate("sara@clinic.com", "Doctor123!").has_value());
    EXPECT_FALSE(auth.authenticate("01012345678", "Doctor123!").has_value());
}

void testReactivateThroughAdminAndLogin() {
    TempDirGuard temp;
    CsvPatientRepository patientRepo((temp.dir / "patients.csv").string());
    CsvDoctorRepository doctorRepo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    EXPECT_TRUE(doctorRepo.add(Doctor(
        1, "Dr. Sara", "Cardiology", 500.0,
        "sara@clinic.com", "01012345678", hash, false
    )));

    std::istringstream input(
        "3\n"
        "1\n"
        "\n"
        "\n"
        "\n"
        "\n"
        "\n"
        "1\n"
        "\n"
        "0\n"
    );
    std::ostringstream output;

    AdminPortal portal(doctorRepo, adminUser(), input, output);
    portal.run();

    EXPECT_CONTAINS(output.str(), "[SUCCESS] Doctor information updated");
    const auto doctor = doctorRepo.getById(1);
    EXPECT_TRUE(doctor.has_value());
    EXPECT_TRUE(doctor->isActive());

    AuthService auth(patientRepo, &doctorRepo);
    EXPECT_TRUE(auth.authenticate("sara@clinic.com", "Doctor123!").has_value());
}

} // namespace

int main() {
    runTest("Admin add doctor", testAddDoctorThroughAdminPortal);
    runTest("Admin edit doctor", testEditDoctorThroughAdminPortal);
    runTest("Admin deactivate doctor", testDeactivateDoctorThroughAdminPortal);
    runTest("Doctor required-field errors", testRequiredFieldsShowError);
    runTest("Doctor login and deactivated login rejection", testDoctorLoginAndDeactivation);
    runTest("Admin reactivate doctor and login", testReactivateThroughAdminAndLogin);

    std::cout << "\nPassed " << g_tests_passed << "/" << g_tests_run << " admin doctor test suites.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
