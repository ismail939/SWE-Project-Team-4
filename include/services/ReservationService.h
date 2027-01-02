#pragma once

#include "models/Appointment.h"
#include "repositories/IAppointmentRepository.h"
#include "repositories/IScheduleRepository.h"
#include <string>

struct ReservationResult {
    bool success = false;
    std::string message;
    Appointment appointment;
};

class ReservationService {
public:
    ReservationService(IAppointmentRepository& appointmentRepo,
                       IScheduleRepository& scheduleRepo,
                       int holdMinutes = 15);

    ReservationResult createTemporaryReservation(int scheduleId,
                                                 int doctorId,
                                                 int patientId,
                                                 const std::string& appointmentDate,
                                                 long long currentEpochSeconds);

    bool isHoldExpired(const Appointment& appointment, long long currentEpochSeconds) const;

private:
    IAppointmentRepository& appointmentRepo_;
    IScheduleRepository& scheduleRepo_;
    int holdMinutes_ = 15;

    std::string generateNextAppointmentId() const;
};
