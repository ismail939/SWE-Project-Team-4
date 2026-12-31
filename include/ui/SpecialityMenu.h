#pragma once
#include "services/SpecialityService.h"
#include <iostream>
#include <istream>
#include <ostream>

class SpecialityMenu {
public:
    explicit SpecialityMenu(
        SpecialityService& service,
        std::istream& in = std::cin,
        std::ostream& out = std::cout
    );
    void showAdminMenu();
    void showPatientBrowse();

private:
    SpecialityService& service_;
    std::istream& in_;
    std::ostream& out_;

    void listAll() const;
    void handleAdd();
    void handleRename();
    void handleDeactivate();
};