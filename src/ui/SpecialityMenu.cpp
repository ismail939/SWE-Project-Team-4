#include "ui/SpecialityMenu.h"
#include <iostream>
#include <limits>
#include <string>

SpecialityMenu::SpecialityMenu(SpecialityService& service) : service_(service) {}

void SpecialityMenu::listAll() const {
    const auto items = service_.getAllSpecialities();
    std::cout << "\n--- Specialities ---\n";
    if (items.empty()) {
        std::cout << "No specialities found.\n";
        return;
    }
    for (const auto& s : items) {
        std::cout << s.getId() << ". " << s.getName()
                  << " [" << (s.isActive() ? "Active" : "Inactive") << "]\n";
    }
}

void SpecialityMenu::handleAdd() {
    std::string name, err;
    std::cout << "Enter speciality name: ";
    std::getline(std::cin, name);
    if (service_.addSpeciality(name, err)) std::cout << "Added successfully.\n";
    else std::cout << "Error: " << err << "\n";
}

void SpecialityMenu::handleRename() {
    listAll();
    int id = 0;
    std::cout << "Enter ID to rename: ";
    if (!(std::cin >> id)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Invalid ID.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::string newName, err;
    std::cout << "Enter new name: ";
    std::getline(std::cin, newName);
    if (service_.renameSpeciality(id, newName, err)) std::cout << "Renamed successfully.\n";
    else std::cout << "Error: " << err << "\n";
}

void SpecialityMenu::handleDeactivate() {
    listAll();
    int id = 0;
    std::cout << "Enter ID to deactivate: ";
    if (!(std::cin >> id)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Invalid ID.\n";
        return;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::string err;
    if (service_.deactivateSpeciality(id, err)) std::cout << "Deactivated successfully.\n";
    else std::cout << "Error: " << err << "\n";
}

void SpecialityMenu::showAdminMenu() {
    while (true) {
        std::cout << "\n=== Admin Portal - Manage Specialities ===\n"
                  << "1. View all specialities\n2. Add speciality\n"
                  << "3. Rename speciality\n4. Deactivate speciality\n0. Back\nChoice: ";
        int choice = -1;
        if (!(std::cin >> choice)) {
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            continue;
        }
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        if (choice == 0) break;
        if (choice == 1) listAll();
        else if (choice == 2) handleAdd();
        else if (choice == 3) handleRename();
        else if (choice == 4) handleDeactivate();
        else std::cout << "Invalid choice.\n";
    }
}

void SpecialityMenu::showPatientBrowse() {
    const auto active = service_.getActiveSpecialities();
    std::cout << "\n--- Available Specialities ---\n";
    if (active.empty()) { std::cout << "No active specialities.\n"; return; }
    for (const auto& s : active) std::cout << s.getId() << ". " << s.getName() << "\n";
}
