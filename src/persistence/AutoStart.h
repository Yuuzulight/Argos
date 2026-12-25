#pragma once
#include <optional>
#include <string>

namespace argos {

struct RunValue {
    virtual ~RunValue() = default;
    // Missing value is an empty string. Read errors return nullopt.
    virtual std::optional<std::wstring> Read() = 0;
    virtual bool Write(const std::wstring& command) = 0;
    virtual bool Remove() = 0;
};

RunValue& CurrentUserRunValue();

class AutoStart {
public:
    AutoStart(RunValue& value, const std::wstring& exe) : m_value(value) {
        if (!exe.empty() && exe.find(L'"') == std::wstring::npos)
            m_command = L"\"" + exe + L"\" --tray";
    }

    std::optional<bool> Enabled() const {
        auto current = m_value.Read();
        if (!current || m_command.empty() || m_command.size() >= 260) return std::nullopt;
        return *current == m_command;
    }

    bool Toggle() {
        auto enabled = Enabled();
        if (!enabled) return false;
        return *enabled ? m_value.Remove() : m_value.Write(m_command);
    }

private:
    RunValue& m_value;
    std::wstring m_command;
};

}
