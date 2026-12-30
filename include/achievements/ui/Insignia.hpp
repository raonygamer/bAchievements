#pragma once

#include <foundry/ui/scene/Geometry.hpp>

namespace foundry::ui::scene
{
    class Painter;
}

/// Native menu and HUD components for the local operator's awards.
namespace achievements::ui
{
    /// A five-point service star. The outline fills when the operator earns its award.
    struct Insignia
    {
        bool Earned;                     ///< Fill the star in the list and notification.
        foundry::ui::scene::Colour Tint; ///< Pre-ramp colour shared with nearby text.

        /// Draws relative to the badge's assigned box.
        /// @param painter Recorder with the parent highlight and reveal already applied.
        /// @param size Local dimensions.
        void Draw(foundry::ui::scene::Painter& painter, foundry::ui::scene::Point size) const;
    };
}
