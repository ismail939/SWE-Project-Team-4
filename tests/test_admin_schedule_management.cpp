#include "models/Doctor.h"
#include "repositories/CsvDoctorRepository.h"
#include "repositories/CsvScheduleRepository.h"
#include "services/ScheduleService.h"
#include "ui/AdminPortal.h"
#include "ui/ScheduleMenu.h"
#include "utils/PasswordHasher.h"
#include "utils/PortalTypes.h"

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
#define EXPECT_EQ(a, b) expect((a) == (b), "Values differ: " #a " == " #b)
#define EXPECT_CONTAINS(text, needle) \
    expect((text).find(needle) != std::string::npos, \
           std::string("Missing output: ") + (needle))

struct TempDirGuard {
    fs::path dir;

    TempDirGuard() {
        static std::atomic<unsigned long long> counter{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() /
              ("clinic_admin_schedule_test_" + std::to_string(now) + "_" +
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

void seedDoctors(CsvDoctorRepository& doctorRepo) {
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    EXPECT_TRUE(doctorRepo.add(Doctor(
        1, "Dr. Dabour", "Cardiology", 50.0,
        "dabour@clinic.com", "01007057363", hash, true
    )));
    EXPECT_TRUE(doctorRepo.add(Doctor(
        2, "Dr. Mona", "Dermatology", 100.0,
        "mona@clinic.com", "01012345678", hash, true
    )));
}

void testServiceValidationAndSorting() {
    TempDirGuard temp;
    CsvDoctorRepository doctorRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository scheduleRepo((temp.dir / "schedules.csv").string());
    seedDoctors(doctorRepo);

    ScheduleService service(scheduleRepo, doctorRepo);
    std::string err;

    // Missing doctor rejected.
    EXPECT_FALSE(service.addSchedule(99, "Monday", "09:00", "17:00", 10, false, err));
    EXPECT_CONTAINS(err, "Doctor not found");

    // Validation failures.
    EXPECT_FALSE(service.addSchedule(1, "Funday", "09:00", "17:00", 10, false, err));
    EXPECT_FALSE(service.addSchedule(1, "Monday", "9:00", "17:00", 10, false, err));
    EXPECT_FALSE(service.addSchedule(1, "Monday", "17:00", "09:00", 10, false, err));
    EXPECT_FALSE(service.addSchedule(1, "Monday", "09:00", "17:00", 0, false, err));
    EXPECT_FALSE(service.addSchedule(1, "Friday", "09:00", "", 0, true, err));
    EXPECT_FALSE(service.addSchedule(1, "Friday", "", "", -1, true, err));

    // Add out of week order and verify sorted Sunday -> Saturday.
    EXPECT_TRUE(service.addSchedule(1, "friday", "", "", 0, true, err));
    EXPECT_TRUE(service.addSchedule(1, "monday", "09:00", "17:00", 10, false, err));
    EXPECT_TRUE(service.addSchedule(1, "sunday", "08:00", "12:00", 5, false, err));
    EXPECT_FALSE(service.addSchedule(1, "MONDAY", "10:00", "14:00", 4, false, err));
    EXPECT_CONTAINS(err, "already exists");

    const auto list = service.getSchedulesByDoctor(1);
    EXPECT_EQ(list.size(), 3u);
    EXPECT_EQ(list[0].getDayOfWeek(), "Sunday");
    EXPECT_EQ(list[1].getDayOfWeek(), "Monday");
    EXPECT_EQ(list[2].getDayOfWeek(), "Friday");

    // Capacity validation.
    EXPECT_FALSE(service.updateCapacity(list[1].getScheduleId(), 0, err));
    EXPECT_TRUE(service.updateCapacity(list[1].getScheduleId(), 15, err));
    EXPECT_EQ(service.getScheduleById(list[1].getScheduleId())->getMaxPatients(), 15);

    // Off day with empty hours and 0 capacity cannot be reopened directly as Working.
    EXPECT_FALSE(service.setDayOff(list[2].getScheduleId(), false, err));
    EXPECT_CONTAINS(err, "valid start and end hours");

    // Working day toggled Off preserves hours and can be reopened.
    EXPECT_TRUE(service.setDayOff(list[1].getScheduleId(), true, err));
    EXPECT_TRUE(service.getScheduleById(list[1].getScheduleId())->isOff());
    EXPECT_EQ(service.getScheduleById(list[1].getScheduleId())->getStartTime(), "09:00");
    EXPECT_TRUE(service.setDayOff(list[1].getScheduleId(), false, err));
    EXPECT_FALSE(service.getScheduleById(list[1].getScheduleId())->isOff());
}

void testAdminPortalManageSchedulesFlow() {
    TempDirGuard temp;
    CsvDoctorRepository doctorRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository scheduleRepo((temp.dir / "schedules.csv").string());
    seedDoctors(doctorRepo);

    std::istringstream input(
        "6\n"        // AdminPortal: Manage doctor schedules & capacity
        "2\n"        // Add Monday working day for doctor 1 (using day number 2)
        "1\n"
        "2\n"
        "n\n"
        "09:00\n"
        "17:00\n"
        "10\n"
        "2\n"        // Add Friday Off day with empty hours and 0 capacity
        "1\n"
        "friday\n"
        "y\n"
        "\n"
        "\n"
        "0\n"
        "2\n"        // Duplicate Monday rejected
        "1\n"
        "MONDAY\n"
        "n\n"
        "10:00\n"
        "14:00\n"
        "5\n"
        "2\n"        // Add Sunday schedule for doctor 2 (ID 3) so the ID prompt runs
        "2\n"
        "sunday\n"
        "n\n"
        "12:00\n"
        "16:00\n"
        "8\n"
        "1\n"        // View schedule for doctor 1
        "1\n"
        "1\n"        // View schedule for doctor 1
        "1\n"
        "4\n"        // Update daily capacity on schedule ID 1 -> 15
        "1\n"
        "1\n"
        "15\n"
        "3\n"        // Edit schedule ID 1 hours (keep day/status/max)
        "1\n"
        "1\n"
        "\n"
        "\n"
        "10:00\n"
        "18:00\n"
        "\n"
        "5\n"        // Toggle schedule ID 1 -> Off
        "1\n"
        "1\n"
        "5\n"        // Toggle schedule ID 1 -> Working (hours preserved)
        "1\n"
        "1\n"
        "5\n"        // Try toggling Friday (empty hours, max 0) -> Working (rejected)
        "1\n"
        "2\n"
        "4\n"        // Cross-doctor protection: doctor 2 cannot touch doctor 1's schedule ID 1
        "2\n"
        "1\n"
        "6\n"        // Delete Friday (ID 2)
        "1\n"
        "2\n"
        "0\n"        // Back to AdminPortal
        "0\n"        // Logout
    );
    std::ostringstream output;

    AdminPortal portal(doctorRepo, adminUser(), input, output, nullptr, &scheduleRepo);
    portal.run();

    const std::string out = output.str();
    EXPECT_CONTAINS(out, "6. Manage doctor schedules & capacity");
    EXPECT_CONTAINS(out, "[SUCCESS] Schedule added.");
    EXPECT_CONTAINS(out, "A schedule for Monday already exists");
    EXPECT_CONTAINS(out, "[SUCCESS] Capacity updated.");
    EXPECT_CONTAINS(out, "[SUCCESS] Schedule updated.");
    EXPECT_CONTAINS(out, "[SUCCESS] Monday marked as Off.");
    EXPECT_CONTAINS(out, "[SUCCESS] Monday marked as Working.");
    EXPECT_CONTAINS(out, "Cannot mark as Working without valid start and end hours");
    EXPECT_CONTAINS(out, "Schedule ID not found for this doctor.");
    EXPECT_CONTAINS(out, "[SUCCESS] Schedule deleted.");

    const auto remaining = scheduleRepo.getByDoctorId(1);
    EXPECT_EQ(remaining.size(), 1u);
    EXPECT_EQ(remaining[0].getDayOfWeek(), "Monday");
    EXPECT_EQ(remaining[0].getStartTime(), "10:00");
    EXPECT_EQ(remaining[0].getEndTime(), "18:00");
    EXPECT_EQ(remaining[0].getMaxPatients(), 15);
    EXPECT_FALSE(remaining[0].isOff());
}

void testUnconfiguredRepositoryAndEofSafety() {
    TempDirGuard temp;
    CsvDoctorRepository doctorRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository scheduleRepo((temp.dir / "schedules.csv").string());

    std::istringstream input("6\n0\n");
    std::ostringstream output;
    AdminPortal portal(doctorRepo, adminUser(), input, output);
    portal.run();
    EXPECT_CONTAINS(output.str(), "Schedule repository is not configured.");

    ScheduleService service(scheduleRepo, doctorRepo);
    std::istringstream eofIn("");
    std::ostringstream eofOut;
    ScheduleMenu menu(service, doctorRepo, eofIn, eofOut);
    menu.showAdminMenu();
}

} // namespace

int main() {
    runTest("ScheduleService validation, capacity, off days, and sorting", testServiceValidationAndSorting);
    runTest("AdminPortal manage schedules & capacity end-to-end flow", testAdminPortalManageSchedulesFlow);
    runTest("Unconfigured schedule repository and EOF safety", testUnconfiguredRepositoryAndEofSafety);

    std::cout << "\nPassed " << g_tests_passed << "/" << g_tests_run
              << " admin schedule management test suites.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
