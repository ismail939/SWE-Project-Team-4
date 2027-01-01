#include "models/Doctor.h"
#include "models/DoctorSchedule.h"
#include "models/Speciality.h"
#include "repositories/CsvDoctorRepository.h"
#include "repositories/CsvScheduleRepository.h"
#include "repositories/CsvSpecialityRepository.h"
#include "services/DoctorDiscoveryService.h"
#include "ui/PatientPortal.h"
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
#define EXPECT_NOT_CONTAINS(text, needle) \
    expect((text).find(needle) == std::string::npos, \
           std::string("Unexpected output: ") + (needle))

struct TempDirGuard {
    fs::path dir;

    TempDirGuard() {
        static std::atomic<unsigned long long> counter{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() /
              ("clinic_weekly_schedule_test_" + std::to_string(now) + "_" +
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

SessionUser patientUser() {
    return SessionUser{1, "Ahmed Gad", "ahmed@gmail.com", UserRole::Patient};
}

void seedBasicData(
    CsvSpecialityRepository& specRepo,
    CsvDoctorRepository& docRepo,
    CsvScheduleRepository& schedRepo
) {
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    EXPECT_TRUE(specRepo.add(Speciality(1, "Cardiology", true, "Heart care.")));
    EXPECT_TRUE(docRepo.add(Doctor(1, "Dr. Sara Ali", "Cardiology", 500.0,
                                   "sara@clinic.com", "01011111111", hash, true, 4.7, 15)));
    EXPECT_TRUE(docRepo.add(Doctor(2, "Dr. Inactive", "Cardiology", 400.0,
                                   "inactive@clinic.com", "01022222222", hash, false)));
    EXPECT_TRUE(docRepo.add(Doctor(3, "Dr. Omar", "Cardiology", 350.0,
                                   "omar@clinic.com", "01033333333", hash, true)));

    EXPECT_TRUE(schedRepo.add(DoctorSchedule(1, 1, "Sunday", "10:00", "14:00", 10, false)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(2, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(3, 1, "Tuesday", "09:00", "17:00", 8, true))); // Off w/ preserved hours
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(4, 1, "Thursday", "12:00", "16:00", 5, false)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(5, 1, "Friday", "", "", 0, true)));

    // Doctor 3: all days off.
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(6, 3, "Friday", "", "", 0, true)));
}

void testWeeklyScheduleServiceStatesAndEdgeCases() {
    TempDirGuard temp;
    CsvSpecialityRepository specRepo((temp.dir / "specialities.csv").string());
    CsvDoctorRepository docRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository schedRepo((temp.dir / "schedules.csv").string());
    seedBasicData(specRepo, docRepo, schedRepo);

    auto counts = [](int doctorId, const std::string& day) {
        if (doctorId != 1) return 0;
        if (day == "Sunday") return 4;   // 4/10 -> Available (6 left)
        if (day == "Monday") return 10;  // 10/10 -> Full
        if (day == "Thursday") return -2; // Clamped to 0/5 -> Available
        return 0;
    };

    DoctorDiscoveryService service(specRepo, docRepo, &schedRepo, counts);

    // Inactive / missing doctor blocked.
    EXPECT_FALSE(service.getDoctorWeeklySchedule(2).has_value());
    EXPECT_FALSE(service.getDoctorWeeklySchedule(99).has_value());

    const auto weekly = service.getDoctorWeeklySchedule(1);
    EXPECT_TRUE(weekly.has_value());
    EXPECT_TRUE(weekly->scheduleSourceAvailable);
    EXPECT_EQ(weekly->days.size(), 7u);

    // Sunday: 4/10 Available (6 left)
    EXPECT_EQ(weekly->days[0].dayOfWeek, "Sunday");
    EXPECT_EQ(weekly->days[0].formatHours(), "10:00-14:00");
    EXPECT_EQ(weekly->days[0].formatCapacity(), "4/10");
    EXPECT_EQ(weekly->days[0].remainingCapacity, 6);
    EXPECT_EQ(weekly->days[0].formatStatus(), "Available (6 left)");
    EXPECT_TRUE(weekly->days[0].canBook);

    // Monday: 10/10 Full
    EXPECT_EQ(weekly->days[1].dayOfWeek, "Monday");
    EXPECT_EQ(weekly->days[1].formatCapacity(), "10/10");
    EXPECT_EQ(weekly->days[1].remainingCapacity, 0);
    EXPECT_EQ(weekly->days[1].formatStatus(), "Full");
    EXPECT_FALSE(weekly->days[1].canBook);

    // Tuesday: Off with preserved hours must stay hidden/non-bookable
    EXPECT_EQ(weekly->days[2].dayOfWeek, "Tuesday");
    EXPECT_EQ(weekly->days[2].formatHours(), "-");
    EXPECT_EQ(weekly->days[2].formatCapacity(), "-");
    EXPECT_EQ(weekly->days[2].formatStatus(), "Off");
    EXPECT_FALSE(weekly->days[2].canBook);

    // Wednesday: unconfigured weekday
    EXPECT_EQ(weekly->days[3].dayOfWeek, "Wednesday");
    EXPECT_FALSE(weekly->days[3].isConfigured);
    EXPECT_EQ(weekly->days[3].formatStatus(), "Off (Not scheduled)");
    EXPECT_FALSE(weekly->days[3].canBook);

    // Thursday: negative booked count clamped to 0
    EXPECT_EQ(weekly->days[4].dayOfWeek, "Thursday");
    EXPECT_EQ(weekly->days[4].formatCapacity(), "0/5");
    EXPECT_EQ(weekly->days[4].remainingCapacity, 5);
    EXPECT_TRUE(weekly->days[4].canBook);

    // Friday: Off
    EXPECT_EQ(weekly->days[5].dayOfWeek, "Friday");
    EXPECT_EQ(weekly->days[5].formatStatus(), "Off");
    EXPECT_FALSE(weekly->days[5].canBook);

    // Saturday: unconfigured weekday
    EXPECT_EQ(weekly->days[6].dayOfWeek, "Saturday");
    EXPECT_FALSE(weekly->days[6].isConfigured);
    EXPECT_FALSE(weekly->days[6].canBook);

    // Overbooked working day treated as Full with 0 remaining
    DoctorDiscoveryService overbookedService(specRepo, docRepo, &schedRepo,
        [](int, const std::string&) { return 12; });
    const auto mon = overbookedService.getDoctorDaySchedule(1, "monday");
    EXPECT_TRUE(mon.has_value());
    EXPECT_EQ(mon->formatCapacity(), "12/10");
    EXPECT_EQ(mon->remainingCapacity, 0);
    EXPECT_EQ(mon->formatStatus(), "Full");
    EXPECT_FALSE(mon->canBook);

    // Missing schedule repo reports unavailable cleanly
    DoctorDiscoveryService noSched(specRepo, docRepo, nullptr);
    const auto noSchedWeekly = noSched.getDoctorWeeklySchedule(1);
    EXPECT_TRUE(noSchedWeekly.has_value());
    EXPECT_FALSE(noSchedWeekly->scheduleSourceAvailable);
    EXPECT_TRUE(noSchedWeekly->days.empty());
}

void testPatientPortalScheduleViewDisableAndConfirmFlow() {
    TempDirGuard temp;
    CsvSpecialityRepository specRepo((temp.dir / "specialities.csv").string());
    CsvDoctorRepository docRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository schedRepo((temp.dir / "schedules.csv").string());
    seedBasicData(specRepo, docRepo, schedRepo);

    int callbackCalls = 0;
    ReservationSelection captured;

    auto counts = [](int doctorId, const std::string& day) {
        if (doctorId != 1) return 0;
        if (day == "Sunday") return 10;   // Full -> Disabled
        if (day == "Monday") return 10;   // Full -> Disabled
        if (day == "Thursday") return 2;  // 2/5 -> [1] Book (3 left)
        return 0;
    };

    auto onReserve = [&](const ReservationSelection& sel) {
        ++callbackCalls;
        captured = sel;
    };

    std::istringstream input(
        "1\n"        // Browse Specialities & Doctors
        "1\n"        // Cardiology
        "1\n"        // Dr. Sara Ali -> opens Weekly Schedule (only Thursday is [1] Book)
        "Monday\n"   // Attempt disabled Full day by name -> rejected
        "Tuesday\n"  // Attempt disabled Off day by name -> rejected
        "2\n"        // Out-of-range Book option (only 1 exists) -> rejected
        "1\n"        // Click [1] Book on Thursday -> Reservation Confirmation
        "0\n"        // Back to Weekly Schedule (must not call callback)
        "1\n"        // Click [1] Book on Thursday again
        "1\n"        // Confirm & Continue to Booking
        "0\n"        // Back to Doctors
        "2\n"        // Dr. Omar (all days off)
        "1\n"        // Attempt to book when all days disabled -> rejected
        "0\n"        // Back to Doctors
        "0\n"        // Back to Specialities
        "0\n"        // Back to Dashboard
        "0\n"        // Logout
    );
    std::ostringstream output;

    PatientPortal portal(
        patientUser(), specRepo, docRepo, &schedRepo, input, output, counts, onReserve
    );
    portal.run();

    const std::string out = output.str();
    EXPECT_CONTAINS(out, "Weekly Schedule & Capacity");
    EXPECT_CONTAINS(out, "10/10");
    EXPECT_CONTAINS(out, "Full");
    EXPECT_CONTAINS(out, "Off");
    EXPECT_CONTAINS(out, "Off (Not scheduled)");
    EXPECT_CONTAINS(out, "2/5");
    EXPECT_CONTAINS(out, "Available (3 left)");
    EXPECT_CONTAINS(out, "[1] Book");
    EXPECT_NOT_CONTAINS(out, "[2] Book");
    EXPECT_CONTAINS(out, "[DISABLED] Booking is unavailable for Monday (Full).");
    EXPECT_CONTAINS(out, "[DISABLED] Booking is unavailable for Tuesday (Off).");
    EXPECT_CONTAINS(out, "Reservation Confirmation");
    EXPECT_CONTAINS(out, "2/5 (3 remaining)");
    EXPECT_CONTAINS(out, "No days are currently available for booking.");

    EXPECT_EQ(callbackCalls, 1);
    EXPECT_EQ(captured.doctorId, 1);
    EXPECT_EQ(captured.doctorName, "Dr. Sara Ali");
    EXPECT_EQ(captured.dayOfWeek, "Thursday");
    EXPECT_EQ(captured.startTime, "12:00");
    EXPECT_EQ(captured.endTime, "16:00");
    EXPECT_EQ(captured.bookedPatients, 2);
    EXPECT_EQ(captured.maxPatients, 5);
    EXPECT_EQ(captured.remainingCapacity, 3);
}

void testConfirmationBlocksIfCapacityBecomesFullAndEofSafety() {
    TempDirGuard temp;
    CsvSpecialityRepository specRepo((temp.dir / "specialities.csv").string());
    CsvDoctorRepository docRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository schedRepo((temp.dir / "schedules.csv").string());
    seedBasicData(specRepo, docRepo, schedRepo);

    int thursdayBooked = 4;
    int callbackCalls = 0;

    // Thursday starts at 4/5 (Available), then hits 5/5 right before patient confirms.
    auto dynamicCounts = [&](int doctorId, const std::string& day) {
        if (doctorId == 1 && day == "Thursday") {
            return thursdayBooked;
        }
        return (doctorId == 1) ? 10 : 0; // Sunday & Monday full
    };

    auto onReserve = [&](const ReservationSelection&) {
        ++callbackCalls;
    };

    {
        // Note: first display reads 4/5, confirmation display reads 4/5, confirm check reads 5/5.
        int calls = 0;
        auto raceCounts = [&](int doctorId, const std::string& day) {
            if (doctorId == 1 && day == "Thursday") {
                ++calls;
                return (calls >= 3) ? 5 : 4;
            }
            return (doctorId == 1) ? 10 : 0;
        };

        std::istringstream input("1\n1\n1\n1\n1\n0\n0\n0\n0\n");
        std::ostringstream output;
        PatientPortal portal(
            patientUser(), specRepo, docRepo, &schedRepo, input, output, raceCounts, onReserve
        );
        portal.run();

        EXPECT_EQ(callbackCalls, 0);
        EXPECT_CONTAINS(output.str(), "no longer available for booking");
    }

    // Without callback, confirmation prints honest info notice instead of claiming persistence.
    {
        thursdayBooked = 2;
        std::istringstream input("1\n1\n1\n1\n1\n0\n0\n0\n0\n");
        std::ostringstream output;
        PatientPortal portal(
            patientUser(), specRepo, docRepo, &schedRepo, input, output, dynamicCounts
        );
        portal.run();

        EXPECT_CONTAINS(output.str(), "Booking persistence & payment module is not connected yet.");
    }

    // Missing schedule repo & EOF safety.
    {
        std::istringstream input("1\n1\n1\n1\n0\n0\n0\n0\n");
        std::ostringstream output;
        PatientPortal portal(patientUser(), specRepo, docRepo, nullptr, input, output);
        portal.run();
        EXPECT_CONTAINS(output.str(), "Schedule unavailable. Booking is disabled.");
    }

    {
        std::istringstream eofIn("1\n1\n1\n");
        std::ostringstream eofOut;
        PatientPortal portal(patientUser(), specRepo, docRepo, &schedRepo, eofIn, eofOut);
        portal.run();
    }
}

} // namespace

int main() {
    runTest("Weekly schedule service states, off/full rules, and edge cases",
            testWeeklyScheduleServiceStatesAndEdgeCases);
    runTest("PatientPortal weekly schedule view, disabled booking, and confirmation flow",
            testPatientPortalScheduleViewDisableAndConfirmFlow);
    runTest("Confirmation re-validates capacity, default notice, no schedule repo, and EOF safety",
            testConfirmationBlocksIfCapacityBecomesFullAndEofSafety);

    std::cout << "\nPassed " << g_tests_passed << "/" << g_tests_run
              << " weekly schedule test suites.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
