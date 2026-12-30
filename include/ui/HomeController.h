#pragma once
#include "services/IAuthService.h"
#include "utils/PortalTypes.h"
#include <functional>
#include <optional>

struct PortalHandlers {
    std::function<void(const SessionUser&)> openPatientPortal;
    std::function<void(const SessionUser&)> openDoctorPortal;
    std::function<void(const SessionUser&)> openAdminPortal;
};

class HomeController {
public:
    HomeController(IAuthService& authService, PortalHandlers handlers);
    void run();

private:
    static constexpr int MAX_LOGIN_ATTEMPTS = 3;

    IAuthService& authService_;
    PortalHandlers handlers_;

    void renderHomeMenu() const;
    void handlePortalSelection(UserRole targetRole);
    std::optional<SessionUser> runPatientEntry();
    std::optional<SessionUser> promptLogin(UserRole expectedRole);
    bool promptPatientRegistration();
    void dispatchToPortal(const SessionUser& user);
};