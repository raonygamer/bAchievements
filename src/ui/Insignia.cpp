#include <achievements/ui/Insignia.hpp>

#include <foundry/ui/scene/Painter.hpp>

#include <algorithm>
#include <array>

namespace achievements::ui
{
    using namespace foundry::ui::scene;

    void Insignia::Draw(Painter& painter, Point size) const
    {
        constexpr std::array<Point, 10> Outline = { { { 0.f, -0.95f }, { 0.25f, -0.31f }, { 1.f, -0.26f }, { 0.43f, 0.2f }, { 0.62f, 0.95f }, { 0.f, 0.53f }, { -0.62f, 0.95f }, { -0.43f, 0.2f }, { -1.f, -0.26f }, { -0.25f, -0.31f } } };
        const auto centre = size * 0.5f;
        const auto radius = std::min(size.X, size.Y) * 0.46f;
        auto previous = centre + Outline.back() * radius;
        for (const auto vertex : Outline)
        {
            const auto point = centre + vertex * radius;
            if (Earned)
                painter.Triangle(centre, previous, point, Tint);
            else
                painter.Line(previous, point, Tint, radius * 0.16f);
            previous = point;
        }
    }
}
