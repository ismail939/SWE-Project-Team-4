#include "models/Doctor.h"
#include "repositories/CsvDoctorRepository.h"
#include "utils/PasswordHasher.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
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
#define EXPECT_EQ(a, b) expect((a) == (b), "Values differ: " #a " == " #b)

struct TempDirGuard {
    fs::path dir;

    TempDirGuard() {
        static std::atomic<unsigned long long> counter{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() /
              ("clinic_doctor_repo_test_" + std::to_string(now) + "_" +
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

void testAddPersistAndReload() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "doctors.csv";
    CsvDoctorRepository repo(csv.string());

    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    Doctor doctor(1, "Dr. Sara", "Cardiology", 500.0,
                  "sara@clinic.com", "01012345678", hash, true);

    EXPECT_TRUE(repo.add(doctor));
    EXPECT_FALSE(repo.add(doctor));
    EXPECT_EQ(repo.nextId(), 2);

    CsvDoctorRepository reload(csv.string());
    const auto saved = reload.getById(1);
    EXPECT_TRUE(saved.has_value());
    EXPECT_EQ(saved->getName(), "Dr. Sara");
    EXPECT_EQ(saved->getSpeciality(), "Cardiology");
    EXPECT_EQ(saved->getConsultationFee(), 500.0);
    EXPECT_EQ(saved->getEmail(), "sara@clinic.com");
    EXPECT_EQ(saved->getPhone(), "01012345678");
    EXPECT_TRUE(saved->isActive());
}

void testEditAndDeactivate() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());

    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    Doctor doctor(1, "Dr. Sara", "Cardiology", 500.0,
                  "sara@clinic.com", "01012345678", hash, true);
    EXPECT_TRUE(repo.add(doctor));

    doctor.setName("Dr. Sara Ali");
    doctor.setSpeciality("Neurology");
    doctor.setConsultationFee(650.0);
    EXPECT_TRUE(repo.update(doctor));

    auto edited = repo.getById(1);
    EXPECT_TRUE(edited.has_value());
    EXPECT_EQ(edited->getName(), "Dr. Sara Ali");
    EXPECT_EQ(edited->getSpeciality(), "Neurology");
    EXPECT_EQ(edited->getConsultationFee(), 650.0);

    edited->deactivate();
    EXPECT_TRUE(repo.update(*edited));
    EXPECT_FALSE(repo.getById(1)->isActive());
    EXPECT_TRUE(repo.getActive().empty());
    EXPECT_TRUE(repo.getBySpeciality("Neurology").empty());
}

void testRequiredFieldsAndDuplicateAccountData() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");

    Doctor missingName(1, "", "Cardiology", 500.0,
                       "sara@clinic.com", "01012345678", hash, true);
    Doctor missingSpeciality(2, "Dr. Sara", "", 500.0,
                             "sara2@clinic.com", "01012345679", hash, true);
    Doctor missingEmail(3, "Dr. Sara", "Cardiology", 500.0,
                        "", "01012345680", hash, true);
    Doctor missingPhone(4, "Dr. Sara", "Cardiology", 500.0,
                        "sara4@clinic.com", "", hash, true);
    Doctor missingPassword(5, "Dr. Sara", "Cardiology", 500.0,
                           "sara5@clinic.com", "01012345681", "", true);

    EXPECT_FALSE(repo.add(missingName));
    EXPECT_FALSE(repo.add(missingSpeciality));
    EXPECT_FALSE(repo.add(missingEmail));
    EXPECT_FALSE(repo.add(missingPhone));
    EXPECT_FALSE(repo.add(missingPassword));

    Doctor first(1, "Dr. One", "Cardiology", 500.0,
                 "one@clinic.com", "01012345678", hash, true);
    EXPECT_TRUE(repo.add(first));
    Doctor duplicateEmail(2, "Dr. Two", "Neurology", 600.0,
                          "one@clinic.com", "01012345679", hash, true);
    Doctor duplicatePhone(3, "Dr. Three", "Neurology", 600.0,
                         "three@clinic.com", "01012345678", hash, true);
    EXPECT_FALSE(repo.add(duplicateEmail));
    EXPECT_FALSE(repo.add(duplicatePhone));
}

void testSpecialityAndActiveFiltering() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");

    Doctor active(1, "Dr. Active", "Cardiology", 300.0,
                  "active@clinic.com", "01012345678", hash, true);
    Doctor inactive(2, "Dr. Inactive", "Cardiology", 400.0,
                    "inactive@clinic.com", "01012345679", hash, false);
    EXPECT_TRUE(repo.add(active));
    EXPECT_TRUE(repo.add(inactive));

    EXPECT_EQ(repo.getActive().size(), 1u);
    EXPECT_EQ(repo.getBySpeciality("Cardiology").size(), 1u);
    EXPECT_EQ(repo.getBySpeciality("Cardiology")[0].getName(), "Dr. Active");
}

void testNormalizedDuplicatesAndUpdateValidation() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");

    Doctor first(1, "Dr. One", "Cardiology", 500.0,
                 "One@Clinic.com", "+201012345678", hash, true);
    EXPECT_TRUE(repo.add(first));

    Doctor duplicateEmail(2, "Dr. Two", "Neurology", 600.0,
                          " one@clinic.COM ", "01012345679", hash, true);
    Doctor duplicatePhone(3, "Dr. Three", "Neurology", 600.0,
                          "three@clinic.com", "01012345678", hash, true);
    EXPECT_FALSE(repo.add(duplicateEmail));
    EXPECT_FALSE(repo.add(duplicatePhone));

    Doctor negativeFee(4, "Dr. Four", "Neurology", -1.0,
                       "four@clinic.com", "01012345680", hash, true);
    EXPECT_FALSE(repo.add(negativeFee));

    Doctor edited = first;
    edited.setEmail("two@clinic.com");
    edited.setPhone("01012345679");
    Doctor second(2, "Dr. Two", "Neurology", 600.0,
                  "two@clinic.com", "01012345679", hash, true);
    EXPECT_TRUE(repo.add(second));
    edited.setEmail("TWO@clinic.com");
    EXPECT_FALSE(repo.update(edited));

    EXPECT_TRUE(repo.getBySpeciality("cardiology").size() == 1);
    EXPECT_TRUE(repo.getBySpeciality("NEUROLOGY").size() == 1);
}

void testReactivateDoctor() {
    TempDirGuard temp;
    CsvDoctorRepository repo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");

    Doctor doctor(1, "Dr. Sara", "Cardiology", 500.0,
                  "sara@clinic.com", "01012345678", hash, false);
    EXPECT_TRUE(repo.add(doctor));
    EXPECT_TRUE(repo.getActive().empty());

    doctor.activate();
    EXPECT_TRUE(repo.update(doctor));
    EXPECT_TRUE(repo.getById(1)->isActive());
    EXPECT_EQ(repo.getActive().size(), 1u);
    EXPECT_EQ(repo.getBySpeciality("Cardiology").size(), 1u);
}

} // namespace

int main() {
    runTest("Doctor repository add, persist, and reload", testAddPersistAndReload);
    runTest("Doctor repository edit and deactivate", testEditAndDeactivate);
    runTest("Doctor repository required fields and duplicates", testRequiredFieldsAndDuplicateAccountData);
    runTest("Doctor active and speciality filtering", testSpecialityAndActiveFiltering);
    runTest("Doctor normalized duplicates and update validation", testNormalizedDuplicatesAndUpdateValidation);
    runTest("Doctor reactivate", testReactivateDoctor);

    std::cout << "\nPassed " << g_tests_passed << "/" << g_tests_run << " doctor repository test suites.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
