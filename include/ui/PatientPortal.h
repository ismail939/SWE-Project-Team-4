#pragma once

#include "repositories/IDoctorRepository.h"
#include "repositories/IScheduleRepository.h"
#include "repositories/ISpecialityRepository.h"
#include "services/DoctorDiscoveryService.h"
#include "utils/PortalTypes.h"

#include <iostream>
#include <istream>
#include <ostream>
#include <vector>

class PatientPortal {
public:
    PatientPortal(
        const SessionUser& patient,
        ISpecialityRepository& specialityRepository,
        IDoctorRepository& doctorRepository,
        IScheduleRepository* scheduleRepository = nullptr,
        std::istream& in = std::cin,
        std::ostream& out = std::cout
    );

    void run();

private:
    const SessionUser& patient_;
    std::istream& in_;
    std::ostream& out_;
    DoctorDiscoveryService discoveryService_;

    void renderMenu() const;
    void browseSpecialities();
    void displaySpecialities(const std::vector<SpecialitySummary>& specialities) const;
    void displayDoctorsForSpeciality(const SpecialitySummary& speciality) const;
};
