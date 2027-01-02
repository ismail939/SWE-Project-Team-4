#include "services/ReservationService.h"

#include <algorithm>
#include <iomanip>
#include <sstream>

ReservationService::ReservationService(IAppointmentRepository& appointmentRepo,
                                       IScheduleRepository& scheduleRepo,
                                       int holdMinutes)
    : appointmentRepo_(appointmentRepo),
      scheduleRepo_(scheduleRepo),
      holdMinutes_(holdMinutes > 0 ? holdMinutes : 15) {}

bool ReservationService::isHoldExpired(const Appointment& appointment,
                                       long long currentEpochSeconds) const {
    return appointment.getStatus() == "Pending payment" &&
           appointment.getHoldExpiresAtEpoch() <= currentEpochSeconds;
}

std::string ReservationService::generateNextAppointmentId() const {
    auto all = appointmentRepo_.findAll();
    int maxNum = 1023;
    for (const auto& appt : all) {
        const auto& id = appt.getAppointmentId();
        if (id.rfind("A-", 0) == 0 && id.size() > 2) {
            try {
                int num = std::stoi(id.substr(2));
                if (num > maxNum) {
                    maxNum = num;
                }
            } catch (...) {
            }
        }
    }
    std::ostringstream oss;
    oss << "A-" << (maxNum + 1);
    return oss.str();
}

ReservationResult ReservationService::createTemporaryReservation(
    int scheduleId,
    int doctorId,
    int patientId,
    const std::string& appointmentDate,
    long long currentEpochSeconds) {
    ReservationResult result;

    auto schedules = scheduleRepo_.getByDoctorId(doctorId);
    const DoctorSchedule* targetSchedule = nullptr;
    for (const auto& sch : schedules) {
        if (sch.getScheduleId() == scheduleId) {
            targetSchedule = &sch;
            break;
        }
    }

    if (targetSchedule == nullptr) {
        result.message = "Schedule not found for the selected doctor.";
        return result;
    }

    if (targetSchedule->isOff()) {
        result.message = "Selected schedule day is off.";
        return result;
    }

    auto existingForSlot = appointmentRepo_.findByScheduleAndDate(scheduleId, appointmentDate);
    int activeCount = 0;

    for (auto& appt : existingForSlot) {
        if (appt.getStatus() == "Pending payment" && isHoldExpired(appt, currentEpochSeconds)) {
            appt.setStatus("Expired");
            appointmentRepo_.update(appt);
            continue;
        }

        if (appt.getStatus() == "Pending payment" || appt.getStatus() == "Confirmed") {
            ++activeCount;
            if (appt.getPatientId() == patientId) {
                result.message = "You already have an active pending or confirmed reservation for this slot.";
                return result;
            }
        }
    }

    if (activeCount >= targetSchedule->getMaxPatients()) {
        result.message = "Schedule has reached full daily capacity.";
        return result;
    }

    Appointment appt;
    appt.setAppointmentId(generateNextAppointmentId());
    appt.setScheduleId(scheduleId);
    appt.setDoctorId(doctorId);
    appt.setPatientId(patientId);
    appt.setAppointmentDate(appointmentDate);
    appt.setStatus("Pending payment");
    appt.setHoldExpiresAtEpoch(currentEpochSeconds + static_cast<long long>(holdMinutes_) * 60LL);

    if (!appointmentRepo_.add(appt)) {
        result.message = "Failed to save temporary reservation.";
        return result;
    }

    result.success = true;
    result.appointment = appt;
    result.message = "Temporary reservation " + appt.getAppointmentId() +
                     " created (Pending payment, 15 minutes hold).";
    return result;
}
