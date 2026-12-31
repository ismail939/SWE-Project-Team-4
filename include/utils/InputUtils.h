#pragma once
#include <algorithm>
#include <cctype>
#include <functional>
#include <iostream>
#include <optional>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <csignal>
#include <termios.h>
#include <unistd.h>
#endif

namespace InputUtils {

namespace detail {

inline std::streambuf* const kInitialCinBuf = std::cin.rdbuf();
inline std::streambuf* const kInitialCoutBuf = std::cout.rdbuf();

inline bool isInteractiveCin(const std::istream& in) {
    if (&in != &std::cin || in.rdbuf() != kInitialCinBuf) {
        return false;
    }
#ifdef _WIN32
    HANDLE hStdin = GetStdHandle(STD_INPUT_HANDLE);
    if (hStdin == INVALID_HANDLE_VALUE || hStdin == nullptr) {
        return false;
    }
    DWORD mode = 0;
    return GetConsoleMode(hStdin, &mode) != 0;
#else
    return ::isatty(STDIN_FILENO) != 0;
#endif
}

inline bool isInteractiveCout(const std::ostream& out) {
    if (&out != &std::cout || out.rdbuf() != kInitialCoutBuf) {
        return false;
    }
#ifdef _WIN32
    HANDLE hStdout = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hStdout == INVALID_HANDLE_VALUE || hStdout == nullptr) {
        return false;
    }
    DWORD mode = 0;
    return GetConsoleMode(hStdout, &mode) != 0;
#else
    return ::isatty(STDOUT_FILENO) != 0;
#endif
}

#ifndef _WIN32
inline volatile sig_atomic_t g_hasSavedTermios = 0;
inline struct termios g_savedTermios{};
inline struct sigaction g_prevSigIntAction{};

inline void restoreTerminalOnSigInt(int sig) {
    if (g_hasSavedTermios) {
        ::tcsetattr(STDIN_FILENO, TCSANOW, &g_savedTermios);
        const char nl = '\n';
        if (::write(STDOUT_FILENO, &nl, 1) < 0) {
            // Best-effort newline output during signal handling.
        }
        g_hasSavedTermios = 0;
    }
    ::sigaction(SIGINT, &g_prevSigIntAction, nullptr);
    ::raise(sig);
}
#endif

class TerminalEchoGuard {
public:
    explicit TerminalEchoGuard(bool enable) {
        if (!enable) {
            return;
        }
#ifdef _WIN32
        hStdin_ = GetStdHandle(STD_INPUT_HANDLE);
        if (hStdin_ == INVALID_HANDLE_VALUE || hStdin_ == nullptr) {
            return;
        }
        if (!GetConsoleMode(hStdin_, &oldMode_)) {
            return;
        }
        DWORD newMode = oldMode_ & ~ENABLE_ECHO_INPUT;
        if (SetConsoleMode(hStdin_, newMode)) {
            active_ = true;
        }
#else
        if (::tcgetattr(STDIN_FILENO, &oldTermios_) != 0) {
            return;
        }
        struct termios newTermios = oldTermios_;
        newTermios.c_lflag &= ~static_cast<tcflag_t>(ECHO | ECHONL);

        g_savedTermios = oldTermios_;
        g_hasSavedTermios = 1;

        struct sigaction oldAction{};
        if (::sigaction(SIGINT, nullptr, &oldAction) == 0 && oldAction.sa_handler != SIG_IGN) {
            g_prevSigIntAction = oldAction;
            struct sigaction sa{};
            sa.sa_handler = restoreTerminalOnSigInt;
            sigemptyset(&sa.sa_mask);
            sa.sa_flags = 0;
            if (::sigaction(SIGINT, &sa, nullptr) == 0) {
                sigIntInstalled_ = true;
            }
        }

        if (::tcsetattr(STDIN_FILENO, TCSANOW, &newTermios) == 0) {
            active_ = true;
        } else {
            g_hasSavedTermios = 0;
            if (sigIntInstalled_) {
                ::sigaction(SIGINT, &g_prevSigIntAction, nullptr);
                sigIntInstalled_ = false;
            }
        }
#endif
    }

    ~TerminalEchoGuard() {
        restore();
    }

    TerminalEchoGuard(const TerminalEchoGuard&) = delete;
    TerminalEchoGuard& operator=(const TerminalEchoGuard&) = delete;

    bool isActive() const { return active_; }

    void restore() {
        if (!active_) {
            return;
        }
#ifdef _WIN32
        SetConsoleMode(hStdin_, oldMode_);
#else
        ::tcsetattr(STDIN_FILENO, TCSANOW, &oldTermios_);
        g_hasSavedTermios = 0;
        if (sigIntInstalled_) {
            ::sigaction(SIGINT, &g_prevSigIntAction, nullptr);
            sigIntInstalled_ = false;
        }
#endif
        active_ = false;
    }

private:
    bool active_ = false;
#ifdef _WIN32
    HANDLE hStdin_ = INVALID_HANDLE_VALUE;
    DWORD oldMode_ = 0;
#else
    struct termios oldTermios_{};
    bool sigIntInstalled_ = false;
#endif
};

} // namespace detail

inline bool clearConsole(std::ostream& out = std::cout) {
    if (!detail::isInteractiveCout(out)) {
        return false;
    }
#ifdef _WIN32
    HANDLE hStdout = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hStdout == INVALID_HANDLE_VALUE || hStdout == nullptr) {
        return false;
    }
    CONSOLE_SCREEN_BUFFER_INFO csbi{};
    if (!GetConsoleScreenBufferInfo(hStdout, &csbi)) {
        return false;
    }
    const DWORD cellCount =
        static_cast<DWORD>(csbi.dwSize.X) * static_cast<DWORD>(csbi.dwSize.Y);
    const COORD homeCoords = {0, 0};
    DWORD count = 0;
    FillConsoleOutputCharacterA(hStdout, ' ', cellCount, homeCoords, &count);
    FillConsoleOutputAttribute(hStdout, csbi.wAttributes, cellCount, homeCoords, &count);
    SetConsoleCursorPosition(hStdout, homeCoords);
    return true;
#else
    out << "\033[2J\033[3J\033[H" << std::flush;
    return true;
#endif
}

inline void pauseForContinue(
    const std::string& prompt = "\nPress Enter to continue...",
    std::istream& in = std::cin,
    std::ostream& out = std::cout
) {
    if (!detail::isInteractiveCin(in) || !detail::isInteractiveCout(out)) {
        return;
    }
    out << prompt << std::flush;
    std::string ignored;
    std::getline(in, ignored);
}

inline std::string trim(const std::string& s) {
    auto isNotSpace = [](unsigned char ch) { return !std::isspace(ch); };
    auto start = std::find_if(s.begin(), s.end(), isNotSpace);
    if (start == s.end()) return "";
    auto end = std::find_if(s.rbegin(), s.rend(), isNotSpace).base();
    return std::string(start, end);
}

inline std::optional<std::string> readLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) {
        return std::nullopt; // EOF
    }
    return trim(line);
}

inline std::optional<std::string> readPassword(
    const std::string& prompt,
    std::istream& in = std::cin,
    std::ostream& out = std::cout
) {
    out << prompt << std::flush;

    const bool suppressEcho = detail::isInteractiveCin(in);
    detail::TerminalEchoGuard echoGuard(suppressEcho);
    const bool echoSuppressed = echoGuard.isActive();

    std::string line;
    const bool ok = static_cast<bool>(std::getline(in, line));

    echoGuard.restore();
    if (echoSuppressed) {
        out << '\n' << std::flush;
    }

    if (!ok) {
        return std::nullopt; // EOF
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return line;
}

inline std::optional<int> readMenuChoice(
    const std::string& prompt,
    int minVal,
    int maxVal,
    const std::function<void()>& redraw = {}
) {
    const auto reportInvalid = [&](const std::string& msg) {
        if (redraw && clearConsole()) {
            redraw();
        }
        std::cout << msg << "\n";
    };

    while (true) {
        auto line = readLine(prompt);
        if (!line.has_value()) {
            return std::nullopt;
        }
        if (line->empty()) {
            reportInvalid(
                "Please enter a number between " + std::to_string(minVal) +
                " and " + std::to_string(maxVal) + "."
            );
            continue;
        }
        bool allDigits = std::all_of(line->begin(), line->end(),
            [](unsigned char ch) { return std::isdigit(ch); });
        if (!allDigits) {
            reportInvalid(
                "Invalid input. Enter a number (" + std::to_string(minVal) +
                "-" + std::to_string(maxVal) + ")."
            );
            continue;
        }
        try {
            int val = std::stoi(*line);
            if (val >= minVal && val <= maxVal) {
                return val;
            }
        } catch (...) {
            // Overflow falls through to the message below.
        }
        reportInvalid(
            "Choice out of range (" + std::to_string(minVal) +
            "-" + std::to_string(maxVal) + ")."
        );
    }
}

} 