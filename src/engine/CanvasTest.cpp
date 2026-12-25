#include "engine/Canvas.h"
#include "skin/IniParser.h"
#include <cassert>
#include <fstream>

using namespace argos;

int main() {
    struct Scale { unsigned dpi; int width, height; };
    // Return to 100% after crossing monitors to catch accumulated scaling.
    for (Scale scale : { Scale{96, 260, 140}, Scale{120, 325, 175}, Scale{144, 390, 210},
                         Scale{192, 520, 280}, Scale{96, 260, 140} }) {
        auto pixels = kSkinCanvas.AtDpi(scale.dpi);
        assert(pixels.width == scale.width && pixels.height == scale.height);
        for (auto name : { "Clock", "CPU", "RAM", "Disk" }) {
            std::ifstream input(std::string("skins/") + name + "/skin.ini", std::ios::binary);
            assert(input);
            auto parsed = ParseIni(input);
            assert(parsed.Ok() && parsed.FindSection("Panel"));
            int meters = 0;
            for (const auto& section : parsed.sections) {
                if (!section.Find("Meter")) continue;
                ++meters;
                auto field = [&](const char* key) {
                    auto value = section.Find(key);
                    assert(value);
                    return std::stoi(*value);
                };
                int x = field("X"), y = field("Y"), w = field("W"), h = field("H");
                assert(x >= 0 && y >= 0 && w > 0 && h > 0);
                assert(x + w <= 260 && y + h <= 140);
                assert((x + w) * scale.dpi <= pixels.width * 96u);
                assert((y + h) * scale.dpi <= pixels.height * 96u);
            }
            assert(meters > 1);
        }
    }
    auto fractional = kSkinCanvas.AtDpi(121);
    assert(fractional.width == 328 && fractional.height == 177);
}
