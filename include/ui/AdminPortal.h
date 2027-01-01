#pragma once

#include "repositories/IDoctorRepository.h"
#include "repositories/IScheduleRepository.h"
#include "repositories/ISpecialityRepository.h"
#include "utils/PortalTypes.h"
#include <iostream>
#include <istream>
#include <ostream>

class AdminPortal {
public:
    AdminPortal(IDoctorRepository& doctorRepository,
                const SessionUser& admin,
                std::istream& in = std::cin,
                std::ostream& out = std::cout,
                ISpecialityRepository* specialityRepository = nullptr,
                IScheduleRepository* scheduleRepository = nullptr);

    void run();

private:
    IDoctorRepository& doctorRepository_;
    const SessionUser& admin_;
    std::istream& in_;
    std::ostream& out_;
    ISpecialityRepository* specialityRepository_;
    IScheduleRepository* scheduleRepository_;

    void renderMenu() const;
    void listDoctors() const;
    void addDoctor();
    void editDoctor();
    void deactivateDoctor();
    void manageSpecialities();
    void manageSchedules();
};