#pragma once

#include "models/Appointment.h"
#include <optional>
#include <string>
#include <vector>

class IAppointmentRepository {
public:
    virtual ~IAppointmentRepository() = default;

    virtual bool add(const Appointment& appointment) = 0;
    virtual bool update(const Appointment& appointment) = 0;
    virtual std::optional<Appointment> findById(const std::string& appointmentId) const = 0;
    virtual std::vector<Appointment> findAll() const = 0;
    virtual std::vector<Appointment> findByScheduleAndDate(int scheduleId,
                                                           const std::string& appointmentDate) const = 0;
    virtual std::vector<Appointment> findByPatientId(int patientId) const = 0;
};
