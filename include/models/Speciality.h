#pragma once
#include <string>
#include <utility>

class Speciality {
public:
    Speciality(int id, std::string name, bool isActive = true, std::string description = "")
        : id_(id),
          name_(std::move(name)),
          isActive_(isActive),
          description_(std::move(description)) {}

    int getId() const { return id_; }
    const std::string& getName() const { return name_; }
    bool isActive() const { return isActive_; }
    const std::string& getDescription() const { return description_; }

    void setName(std::string name) { name_ = std::move(name); }
    void setActive(bool active) { isActive_ = active; }
    void setDescription(std::string description) { description_ = std::move(description); }

private:
    int id_;
    std::string name_;
    bool isActive_;
    std::string description_;
};