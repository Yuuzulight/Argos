#include "skin/Skin.h"
#include "skin/IniParser.h"
#include "theme/Theme.h"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

using namespace argos;

namespace
{

int ReadInt(const IniSection &section, const char *key, int fallback)
{
    const std::string *v = section.Find(key);
    return v ? std::atoi(v->c_str()) : fallback;
}

bool ReadBool(const IniSection &section, const char *key, bool fallback)
{
    const std::string *v = section.Find(key);
    if (!v)
        return fallback;
    return *v == "1" || *v == "true" || *v == "True";
}

} // namespace

SkinLoadResult argos::LoadSkin(const std::wstring &iniPath, D2DContext &ctx, const Provider &provider)
{
    SkinLoadResult result;

    auto fail = [&](int line, std::string key) {
        result.diagnostics.push_back({iniPath, line, key, result.error, true});
        return std::move(result);
    };
    std::ifstream file(iniPath, std::ios::binary);
    if (!file)
    {
        result.error = "could not open skin file";
        return fail(0, "");
    }

    IniParseResult parsed = ParseIni(file);
    if (!parsed.Ok())
    {
        if (parsed.error->line > 0)
        {
            result.error = "line " + std::to_string(parsed.error->line) + ": ";
        }
        result.error += parsed.error->message;
        return fail(parsed.error->line, parsed.error->key);
    }

    const IniSection *widgetSection = parsed.FindSection("Widget");
    if (!widgetSection)
    {
        result.error = "missing [Widget] section";
        return fail(0, "Widget");
    }

    auto skin = std::make_unique<Skin>();
    auto prefs = skin->prefs = provider.read();
    auto path = std::filesystem::path(iniPath).parent_path().parent_path() / L"theme.ini";
    std::ifstream themeFile(path, std::ios::binary);
    IniParseResult theme;
    if (themeFile && !prefs.high)
    {
        theme = ParseIni(themeFile);
        if (theme.error)
            result.diagnostics.push_back(
                {path.wstring(), theme.error->line, theme.error->key, theme.error->message, false});
    }
    auto sectionTheme = theme.Ok() ? theme.FindSection("Theme") : nullptr;
    auto name = sectionTheme ? sectionTheme->Find("Preset") : nullptr;
    auto defaults = Preset(name ? *name : "", prefs.high);
    auto vars = defaults;
    if (sectionTheme)
        for (auto &[key, value] : sectionTheme->entries)
            if (key != "Preset")
                vars[key] = value;
    size_t remaining = kMaxIniBytes;
    for (auto &section : parsed.sections)
    {
        std::set<std::string> seen;
        static const std::set<std::string> known = {"X",
                                                    "Y",
                                                    "Monitor",
                                                    "UpdateInterval",
                                                    "ClickThrough",
                                                    "Layout",
                                                    "Align",
                                                    "AutoSize",
                                                    "Gap",
                                                    "Padding",
                                                    "Background",
                                                    "Radius",
                                                    "Measure",
                                                    "Drive",
                                                    "Format",
                                                    "Samples",
                                                    "StrokeWidth",
                                                    "CornerRadius",
                                                    "BorderWidth",
                                                    "BorderColor",
                                                    "Meter",
                                                    "MeasureName",
                                                    "Font",
                                                    "Size",
                                                    "W",
                                                    "H",
                                                    "Color",
                                                    "TrackColor",
                                                    "FillColor",
                                                    "OnClick",
                                                    "OnMiddleClick",
                                                    "OnScrollUp",
                                                    "OnScrollDown"};
        for (size_t i = 0; i < section.entries.size(); ++i)
        {
            auto &[key, value] = section.entries[i];
            auto warn = [&](std::string why) {
                result.diagnostics.push_back({iniPath, section.lines[i], key, why, false});
            };
            if (!known.count(key))
                warn("unknown key");
            if (!seen.insert(key).second)
                warn("duplicate key ignored");
            auto expanded = Expand(value, vars);
            if (!expanded)
            {
                warn("theme cycle or expansion limit");
                expanded = Expand(value, defaults);
            }
            if (!expanded || expanded->size() > remaining)
            {
                result.error = "theme expansion exceeds limit";
                return fail(section.lines[i], key);
            }
            value = *expanded;
            remaining -= value.size();
            if (key == "Align" && value != "Start" && value != "Center" && value != "End" && value != "Stretch")
            {
                warn("invalid alignment, using Start");
                value = "Start";
            }
            if ((key == "AutoSize" || key == "ClickThrough") && value != "0" && value != "1" && value != "true" &&
                value != "True" && value != "false" && value != "False")
            {
                warn("expected boolean 0, 1, true or false");
                value = key == "AutoSize" ? "1" : "0";
            }
            for (auto event : events)
                if (key == event && !Registry::validBuiltin(value))
                {
                    warn("unknown action or invalid argument, binding disabled");
                    value.clear();
                }
            if (key == "Color" || key == "FillColor" || key == "TrackColor" || key == "BorderColor" ||
                key == "Background")
            {
                auto token = key == "Color"         ? "text"
                             : key == "BorderColor" ? "border"
                             : key == "FillColor" && section.Find("Meter") && *section.Find("Meter") == "RoundRect"
                                 ? "surface"
                             : key == "FillColor"  ? "accent"
                             : key == "TrackColor" ? "surface"
                                                   : "bg";
                if (value.size() != 8 || value.find_first_not_of("0123456789abcdefABCDEF") != value.npos)
                {
                    warn("expected AARRGGBB");
                    value = defaults.at(token);
                }
                if (prefs.high && !(key == "FillColor" && value.substr(0, 2) == "00"))
                    value = defaults.at(token);
            }
            for (auto numeric : {"W", "H", "Gap", "Padding", "Radius", "Size", "X", "Y", "Monitor", "UpdateInterval"})
            {
                if (key != numeric)
                    continue;
                char *end;
                auto n = std::strtod(value.c_str(), &end);
                if (value.empty() || *end || !std::isfinite(n) ||
                    n > (key == "UpdateInterval"    ? 2147483647.
                         : key == "X" || key == "Y" ? 1000000.
                                                    : 8192.) ||
                    n < ((key == "X" || key == "Y") ? -1000000. : 0.) || (key == "Size" && !n))
                {
                    warn("invalid number");
                    value = key == "Size" ? "14" : "0";
                }
            }
        }
        if (prefs.high && section.Find("Meter"))
        {
            for (auto key : {"Color", "FillColor", "TrackColor", "BorderColor"})
                if (!section.Find(key))
                    section.entries.emplace_back(
                        key, defaults.at(key == std::string("BorderColor") ? "border"
                                         : key == std::string("FillColor") && *section.Find("Meter") == "RoundRect"
                                             ? "surface"
                                         : key == std::string("Color")     ? "text"
                                         : key == std::string("FillColor") ? "accent"
                                                                           : "surface"));
        }
    }
    auto bind = [](const IniSection &sec, Bindings &actions) {
        for (int i = 0; i < 4; ++i)
            if (auto a = sec.Find(events[i]))
                actions[i] = *a;
    };
    auto &w = *widgetSection;
    bind(w, skin->actions);
    auto number = [](const IniSection &s, const char *key, float fallback = 0.f) {
        return s.Find(key) ? float(std::atof(s.Find(key)->c_str())) : fallback;
    };
    if (auto layout = w.Find("Layout"))
    {
        skin->row = *layout == "HStack";
        skin->stack = skin->row || *layout == "VStack";
        if (!skin->stack)
        {
            result.error = "expected HStack or VStack";
            return fail(w.Line("Layout"), "Layout");
        }
    }
    bool hug = skin->stack && ReadBool(w, "AutoSize", true);
    skin->frame = {number(w, "W", hug ? 0 : 260), number(w, "H", hug ? 0 : 140)};
    skin->gap = number(w, "Gap");
    skin->pad = number(w, "Padding");
    if (auto a = w.Find("Align"))
        skin->align = *a == "End"       ? Align::End
                      : *a == "Stretch" ? Align::Stretch
                      : *a == "Center"  ? Align::Center
                                        : Align::Start;
    skin->card = skin->stack || w.Find("Background") || prefs.high;
    auto bg = w.Find("Background");
    auto color = std::strtoul(bg ? bg->c_str() : defaults.at("bg").c_str(), nullptr, 16);
    skin->background = D2D1::ColorF(color & 0xffffff, (color >> 24) / 255.f);
    skin->radius = number(w, "Radius", 10);
    skin->widget.monitorIndex = ReadInt(*widgetSection, "Monitor", 0);
    skin->widget.x = ReadInt(*widgetSection, "X", 40);
    skin->widget.y = ReadInt(*widgetSection, "Y", 40);
    skin->widget.updateIntervalMs = ReadInt(*widgetSection, "UpdateInterval", 1000);
    if (skin->widget.updateIntervalMs <= 0)
    {
        skin->widget.updateIntervalMs = 1000;
    }
    skin->widget.clickThrough = ReadBool(*widgetSection, "ClickThrough", false);

    // Reject any non-[Widget] section that declares neither a measure nor a
    // meter -- e.g. a typo'd key name (Metter= instead of Meter=) would
    // otherwise silently produce a missing meter with no diagnostic at all.
    for (const IniSection &section : parsed.sections)
    {
        if (section.name == "Widget")
            continue;
        if (section.Find("Measure") || section.Find("Meter"))
            continue;
        result.error = "[" + section.name + "]: section has neither Measure= nor Meter=";
        return fail(section.header, "Meter");
    }

    // Pass 1: every section with a Measure= key becomes a Measure, indexed
    // by section name so meters can bind to it by that name in pass 2.
    std::map<std::string, Measure *> measuresByName;
    for (const IniSection &section : parsed.sections)
    {
        if (section.name == "Widget")
            continue;
        const std::string *measureClass = section.Find("Measure");
        if (!measureClass)
            continue;

        std::string error;
        auto measure = CreateMeasure(*measureClass, section, error);
        if (!measure)
        {
            result.error = "[" + section.name + "]: " + error;
            return fail(section.Line("Measure"), "Measure");
        }
        measuresByName[section.name] = measure.get();
        skin->measures.push_back(std::move(measure));
    }

    // Pass 2: every section with a Meter= key becomes a Meter, bound to the
    // measure its MeasureName= key names.
    for (const IniSection &section : parsed.sections)
    {
        if (section.name == "Widget")
            continue;
        const std::string *meterClass = section.Find("Meter");
        if (!meterClass)
            continue;

        Measure *source = nullptr;
        bool spacer = *meterClass == "Spacer";
        if (!spacer && (*meterClass != "RoundRect" || section.Find("MeasureName")))
        {
            auto ref = section.Find("MeasureName");
            if (!ref || !measuresByName.count(*ref))
            {
                result.error = "missing or undefined measure";
                return fail(section.Line("MeasureName"), "MeasureName");
            }
            source = measuresByName.at(*ref);
        }
        std::string error;
        auto meter = CreateMeter(*meterClass, section, source, ctx, error, prefs.scale);
        if (!meter)
        {
            result.error = "[" + section.name + "]: " + error;
            return fail(section.Line("Meter"), "Meter");
        }
        bind(section, meter->actions);
        bool bar = *meterClass == "Bar";
        meter->requested = {number(section, "W", bar ? 100 : 0), number(section, "H", bar ? 8 : 0), 0, 0, spacer};
        skin->meters.push_back(std::move(meter));
    }

    result.skin = std::move(skin);
    return result;
}
