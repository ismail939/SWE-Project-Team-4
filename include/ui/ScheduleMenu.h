#pragma once

#include "repositories/IDoctorRepository.h"
#include "services/ScheduleService.h"

#include <iostream>
#include <istream>
#include <ostream>
#include <vector>

class ScheduleMenu {
public:
    ScheduleMenu(
        ScheduleService& service,
        IDoctorRepository& doctorRepository,
        std::istream& in = std::cin,
        std::ostream& out = std::cout
    );

    void showAdminMenu();

private:
    ScheduleService& service_;
    IDoctorRepository& doctorRepository_;
    std::istream& in_;
    std::ostream& out_;

    void listDoctors() const;
    void printDoctorSchedules(int doctorId) const;
    void printScheduleRow(const DoctorSchedule& schedule) const;
    bool selectDoctor(int& outDoctorId);
    std::optional<DoctorSchedule> selectDoctorSchedule(
        int doctorId,
        const std::string& prompt
    );

    void handleViewDoctorSchedule();
    void handleAddSchedule();
    void handleEditSchedule();
    void handleUpdateCapacity();
    void handleToggleOffDay();
    void handleDeleteSchedule();
};
