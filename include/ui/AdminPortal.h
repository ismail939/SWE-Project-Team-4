#pragma once

#include "repositories/IDoctorRepository.h"
#include "utils/PortalTypes.h"
#include <iostream>
#include <istream>
#include <ostream>

class AdminPortal {
public:
    AdminPortal(IDoctorRepository& doctorRepository,
                const SessionUser& admin,
                std::istream& in = std::cin,
                std::ostream& out = std::cout);

    void run();

private:
    IDoctorRepository& doctorRepository_;
    const SessionUser& admin_;
    std::istream& in_;
    std::ostream& out_;

    void renderMenu() const;
    void listDoctors() const;
    void addDoctor();
    void editDoctor();
    void deactivateDoctor();
};
