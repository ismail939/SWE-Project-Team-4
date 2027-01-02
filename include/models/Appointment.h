#pragma once

#include <string>
#include <utility>

class Appointment {
public:
    Appointment() = default;
    Appointment(std::string appointmentId,
                int scheduleId,
                int doctorId,
                int patientId,
                std::string appointmentDate,
                std::string status,
                long long holdExpiresAtEpoch)
        : appointmentId_(std::move(appointmentId)),
          scheduleId_(scheduleId),
          doctorId_(doctorId),
          patientId_(patientId),
          appointmentDate_(std::move(appointmentDate)),
          status_(std::move(status)),
          holdExpiresAtEpoch_(holdExpiresAtEpoch) {}

    const std::string& getAppointmentId() const { return appointmentId_; }
    int getScheduleId() const { return scheduleId_; }
    int getDoctorId() const { return doctorId_; }
    int getPatientId() const { return patientId_; }
    const std::string& getAppointmentDate() const { return appointmentDate_; }
    const std::string& getStatus() const { return status_; }
    long long getHoldExpiresAtEpoch() const { return holdExpiresAtEpoch_; }

    void setAppointmentId(std::string id) { appointmentId_ = std::move(id); }
    void setScheduleId(int scheduleId) { scheduleId_ = scheduleId; }
    void setDoctorId(int doctorId) { doctorId_ = doctorId; }
    void setPatientId(int patientId) { patientId_ = patientId; }
    void setAppointmentDate(std::string date) { appointmentDate_ = std::move(date); }
    void setStatus(std::string status) { status_ = std::move(status); }
    void setHoldExpiresAtEpoch(long long expiresAt) { holdExpiresAtEpoch_ = expiresAt; }

private:
    std::string appointmentId_;
    int scheduleId_ = 0;
    int doctorId_ = 0;
    int patientId_ = 0;
    std::string appointmentDate_;
    std::string status_;
    long long holdExpiresAtEpoch_ = 0;
};
