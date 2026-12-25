#include "persistence/AutoStart.h"
#include <windows.h>

using namespace argos;

namespace {
constexpr auto kRun = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

class RegistryRunValue : public RunValue {
public:
    std::optional<std::wstring> Read() override {
        wchar_t command[260];
        DWORD bytes = sizeof(command);
        auto status = RegGetValueW(HKEY_CURRENT_USER, kRun, L"Argos", RRF_RT_REG_SZ,
                                   nullptr, command, &bytes);
        if (status == ERROR_FILE_NOT_FOUND) return L"";
        if (status != ERROR_SUCCESS) return std::nullopt;
        return command;
    }

    bool Write(const std::wstring& command) override {
        return RegSetKeyValueW(HKEY_CURRENT_USER, kRun, L"Argos", REG_SZ, command.c_str(),
                               static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    }

    bool Remove() override {
        return RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, L"Argos") == ERROR_SUCCESS;
    }
};
}

RunValue& argos::CurrentUserRunValue() {
    static RegistryRunValue value;
    return value;
}
