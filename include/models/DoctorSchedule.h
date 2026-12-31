#pragma once

#include <string>
#include <utility>

class DoctorSchedule {
public:
    DoctorSchedule() = default;
    DoctorSchedule(int scheduleId,
                   int doctorId,
                   std::string dayOfWeek,
                   std::string startTime,
                   std::string endTime,
                   int maxPatients,
                   bool isOff = false)
        : scheduleId_(scheduleId),
          doctorId_(doctorId),
          dayOfWeek_(std::move(dayOfWeek)),
          startTime_(std::move(startTime)),
          endTime_(std::move(endTime)),
          maxPatients_(maxPatients),
          isOff_(isOff) {}

    int getScheduleId() const { return scheduleId_; }
    int getDoctorId() const { return doctorId_; }
    const std::string& getDayOfWeek() const { return dayOfWeek_; }
    const std::string& getStartTime() const { return startTime_; }
    const std::string& getEndTime() const { return endTime_; }
    int getMaxPatients() const { return maxPatients_; }
    bool isOff() const { return isOff_; }

    void setScheduleId(int scheduleId) { scheduleId_ = scheduleId; }
    void setDoctorId(int doctorId) { doctorId_ = doctorId; }
    void setDayOfWeek(std::string dayOfWeek) { dayOfWeek_ = std::move(dayOfWeek); }
    void setStartTime(std::string startTime) { startTime_ = std::move(startTime); }
    void setEndTime(std::string endTime) { endTime_ = std::move(endTime); }
    void setMaxPatients(int maxPatients) { maxPatients_ = maxPatients; }
    void setOff(bool isOff) { isOff_ = isOff; }

private:
    int scheduleId_ = 0;
    int doctorId_ = 0;
    std::string dayOfWeek_;
    std::string startTime_;
    std::string endTime_;
    int maxPatients_ = 0;
    bool isOff_ = false;
};
