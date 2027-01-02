#include "repositories/CsvAppointmentRepository.h"
#include "repositories/IScheduleRepository.h"
#include "services/ReservationService.h"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <vector>

namespace {
class InMemoryScheduleRepository : public IScheduleRepository {
public:
    std::vector<DoctorSchedule> schedules;

    bool add(const DoctorSchedule& schedule) override {
        schedules.push_back(schedule);
        return true;
    }
    bool update(const DoctorSchedule& schedule) override {
        for (auto& s : schedules) {
            if (s.getScheduleId() == schedule.getScheduleId()) {
                s = schedule;
                return true;
            }
        }
        return false;
    }
    bool remove(int scheduleId) override {
        for (auto it = schedules.begin(); it != schedules.end(); ++it) {
            if (it->getScheduleId() == scheduleId) {
                schedules.erase(it);
                return true;
            }
        }
        return false;
    }
    std::optional<DoctorSchedule> getById(int scheduleId) const override {
        for (const auto& s : schedules) {
            if (s.getScheduleId() == scheduleId) return s;
        }
        return std::nullopt;
    }
    std::vector<DoctorSchedule> getAll() const override { return schedules; }
    int nextId() const override { return static_cast<int>(schedules.size()) + 1; }
};
} // namespace

int main() {
    const std::string csvPath = "/tmp/test_appointments_us06.csv";
    std::filesystem::remove(csvPath);

    InMemoryScheduleRepository scheduleRepo;
    scheduleRepo.add(DoctorSchedule(10, 5, "Monday", "09:00", "12:00", 2, false));

    CsvAppointmentRepository apptRepo(csvPath);
    ReservationService service(apptRepo, scheduleRepo, 15);

    const long long t0 = 1700000000LL;

    // 1. First temporary reservation -> Pending payment, 15-min hold
    auto r1 = service.createTemporaryReservation(10, 5, 101, "2027-01-10", t0);
    assert(r1.success);
    assert(r1.appointment.getStatus() == "Pending payment");
    assert(r1.appointment.getHoldExpiresAtEpoch() == t0 + 900);

    // 2. Duplicate active reservation for same patient -> rejected
    auto rDup = service.createTemporaryReservation(10, 5, 101, "2027-01-10", t0 + 60);
    assert(!rDup.success);

    // 3. Second patient fills capacity (2/2) -> succeeds
    auto r2 = service.createTemporaryReservation(10, 5, 102, "2027-01-10", t0 + 120);
    assert(r2.success);

    // 4. Third patient when full -> rejected
    auto rFull = service.createTemporaryReservation(10, 5, 103, "2027-01-10", t0 + 180);
    assert(!rFull.success);

    // 5. After 15 minutes hold expires -> expired holds freed and new reservation succeeds
    auto rAfterExpiry = service.createTemporaryReservation(10, 5, 103, "2027-01-10", t0 + 901);
    assert(rAfterExpiry.success);

    std::filesystem::remove(csvPath);
    return 0;
}
