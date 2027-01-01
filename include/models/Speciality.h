#pragma once
#include <string>
#include <utility>

class Speciality {
public:
    Speciality(int id, std::string name, bool isActive = true)
        : id_(id), name_(std::move(name)), isActive_(isActive) {}

    int getId() const { return id_; }
    const std::string& getName() const { return name_; }
    bool isActive() const { return isActive_; }

    void setName(std::string name) { name_ = std::move(name); }
    void setActive(bool active) { isActive_ = active; }

private:
    int id_;
    std::string name_;
    bool isActive_;
};
