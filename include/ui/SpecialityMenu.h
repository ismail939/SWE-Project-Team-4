#pragma once
#include "services/SpecialityService.h"

class SpecialityMenu {
public:
    explicit SpecialityMenu(SpecialityService& service);
    void showAdminMenu();
    void showPatientBrowse();

private:
    SpecialityService& service_;
    void listAll() const;
    void handleAdd();
    void handleRename();
    void handleDeactivate();
};
