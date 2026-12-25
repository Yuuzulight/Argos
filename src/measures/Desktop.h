#pragma once
#include "Measure.h"
#include <functional>
#include <optional>
#include <vector>
#include <map>
#include <cstdint>
namespace argos {
using Text = std::wstring;
struct Workspace {
    std::vector<Text> ids;
    size_t active;
    bool named = false;
};
struct Focus {
    Text title, app;
};
enum class Playback { Playing, Paused, Stopped };
enum class Transport { PlayPause, Next, Prev };
using SessionControl = std::function<bool(Transport)>;
struct Media {
    Text track, artist;
    Playback state;
    int64_t elapsed, duration;
    SessionControl send; // Captures the exact session that provided this metadata.
    std::function<bool(int64_t)> seekSeconds{};
};
struct Volume {
    int percent;
    bool muted;
};
enum class Sound { Up, Down, ToggleMute };
struct Battery {
    int percent;
    bool charging;
    std::optional<bool> ac;
};
struct Counters {
    uint64_t rx, tx;
};
struct Snapshot {
    uint64_t ms;
    std::map<uint64_t, Counters> links;
};
template <class T> using Read = std::function<std::optional<T>()>;
template <class T> class Source : public Measure {
    Read<T> read;

  protected:
    std::optional<T> value;

  public:
    explicit Source(Read<T> fn) : read(std::move(fn)) {}
    void Update() override { value = read(); }
    const std::optional<T> &sample() const { return value; }
    double ValueFraction() const override { return 0; }
};
class WorkspaceMeasure : public Source<Workspace> {
  public:
    using Source::Source;
    Text ValueText() const override;
};
Text WorkspaceLabel(const Workspace &desktop, Text label, float measured, float available);
Text Ellipsize(Text text, const std::function<float(const Text &)> &width);
class ActiveWindowMeasure : public Source<Focus> {
  public:
    using Source::Source;
    Text ValueText() const override;
};
class MediaMeasure : public Source<Media> {
  public:
    using Source::Source;
    SessionControl binding() const { return value ? value->send : SessionControl{}; }
    bool control(Transport action) const {
        auto send = binding();
        return send && send(action);
    }
    Text ValueText() const override;
    double ValueFraction() const override;
};
class AudioVolumeMeasure : public Source<Volume> {
    std::function<bool(Sound)> send;

  public:
    AudioVolumeMeasure(Read<Volume> read, std::function<bool(Sound)> fn) : Source(read), send(fn) {}
    bool control(Sound action) { return send(action); }
    Text ValueText() const override;
    double ValueFraction() const override;
};
class BatteryMeasure : public Source<Battery> {
  public:
    using Source::Source;
    Text ValueText() const override;
    double ValueFraction() const override;
};
class NetworkMeasure : public Source<Snapshot> {
  public:
    using Source::Source;
    double rx = 0, tx = 0;
    void Update() override;
    Text ValueText() const override;
};
std::unique_ptr<Measure> DesktopMeasure(const std::string &name);
Read<Media> NativeMediaReader();
std::unique_ptr<Measure> NativeMedia();
} // namespace argos
