// Included in Meter.cpp's anonymous namespace.
class Visual final : public Meter
{
  public:
    Measure *source;
    D2D1_COLOR_F fill, track;
    float stroke, radius;
    bool card, arc;
    std::vector<float> samples;
    size_t cursor = 0, count = 0;
    Visual(VisualKind type, const IniSection &config, Measure *m, D2D1_RECT_F bounds) : source(m)
    {
        m_bounds = bounds;
        auto number = [&](const char *key, float fallback, float low, float high) {
            auto s = config.Find(key);
            float n = s ? float(std::atof(s->c_str())) : fallback;
            return std::isfinite(n) ? std::clamp(n, low, high) : fallback;
        };
        card = type == VisualKind::Card;
        arc = type == VisualKind::Arc;
        fill = ReadColor(config, "FillColor", D2D1::ColorF(.3f, .65f, .95f));
        track = ReadColor(config, card ? "BorderColor" : "TrackColor", D2D1::ColorF(1, 1, 1, .15f));
        stroke = card ? number("BorderWidth", 0, 0, 100) : number("StrokeWidth", 2, .1f, 100);
        radius = number("CornerRadius", 10, 0, 1000);
        if (!card && !arc)
            samples.resize(size_t(number("Samples", 60, 2, 4096)));
    }
    void Sample() override
    {
        if (samples.empty())
            return;
        samples[cursor] = float(source->ValueFraction());
        cursor = (cursor + 1) % samples.size();
        count = (std::min)(count + 1, samples.size());
    }
    void Render(D2DContext &ctx) override
    {
        const auto &rect = m_bounds;
        auto target = ctx.DrawingTarget();
        if (!target)
            return;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        if (FAILED(target->CreateSolidColorBrush(fill, &brush)))
            return ctx.ResourceFailed();
        if (card)
        {
            auto box = D2D1::RoundedRect(rect, radius, radius);
            target->FillRoundedRectangle(box, brush.Get());
            brush->SetColor(track);
            if (stroke)
                target->DrawRoundedRectangle(box, brush.Get(), stroke);
            return;
        }
        float width = rect.right - rect.left, height = rect.bottom - rect.top;
        float r = ((std::min)(width, height) - stroke) / 2;
        auto center = D2D1::Point2F(rect.left + width / 2, rect.top + height / 2);
        float fraction = float(source->ValueFraction());
        if (arc)
        {
            if (r <= 0)
                return;
            auto circle = D2D1::Ellipse(center, r, r);
            brush->SetColor(track);
            target->DrawEllipse(circle, brush.Get(), stroke);
            if (fraction <= 0)
                return;
            brush->SetColor(fill);
            if (fraction >= 1)
            {
                target->DrawEllipse(circle, brush.Get(), stroke);
                return;
            }
        }
        else if (count < 2)
            return;
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;
        target->GetFactory(&factory);
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink)))
            return ctx.ResourceFailed();
        if (arc)
        {
            float angle = fraction * 6.283185307f;
            sink->BeginFigure({center.x, center.y - r}, D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddArc(D2D1::ArcSegment({center.x + r * std::sin(angle), center.y - r * std::cos(angle)}, {r, r}, 0,
                                          D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                          fraction > .5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
        }
        else
        {
            for (size_t i = 0; i < count; ++i)
            {
                float value = samples[(cursor + samples.size() - count + i) % samples.size()];
                auto point = D2D1::Point2F(rect.right - width * (count - 1 - i) / (samples.size() - 1),
                                           rect.bottom - height * value);
                if (i)
                    sink->AddLine(point);
                else
                    sink->BeginFigure(point, D2D1_FIGURE_BEGIN_HOLLOW);
            }
        }
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (SUCCEEDED(sink->Close()))
            target->DrawGeometry(path.Get(), brush.Get(), stroke);
        else
            ctx.ResourceFailed();
    }
};
