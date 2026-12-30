#pragma once

#include <achievements/progress/Ledger.hpp>

#include <foundry/ui/screens/MenuPageScene.hpp>

namespace achievements::ui
{
    /// Persistence status shown beside the operator's total.
    enum class Storage
    {
        Ready,      ///< Profile has a writable ledger.
        NoProfile,  ///< BLACK is running without a saved operator.
        Unavailable ///< Progress is available in memory only.
    };

    /// A scrollable child of either native title menu or the pause menu.
    class AchievementScene final : public foundry::ui::screens::MenuPageScene
    {
    public:
        /// @param entries Snapshot of all awards on this visit.
        /// @param status How progress is being saved.
        /// @param parent Exact movie spelling to reopen on Back.
        /// @param paused True when opened from the mission's pause menu.
        AchievementScene(const progress::Catalogue& entries, Storage status, std::string_view parent, bool paused);

        /// Updates the requirement after controller, keyboard or pointer selection.
        /// @param frontEnd Active group handling this visit.
        void FrontEndUpdate(black::FrontEnd& frontEnd) override;

    private:
        /// Builds a design using the current front end's rails and prompts.
        /// @param entries List in navigation order.
        /// @param paused True for the in-game design.
        /// @return Localized native menu definition.
        static foundry::ui::screens::MenuPageDesign Design(const progress::Catalogue& entries, bool paused);

        /// Refreshes the focused goal and localized progress when necessary.
        void Refresh();

        /// Follows BLACK's read-only Objective Status page, which accepts either exit button.
        /// @param frontEnd Current page owner.
        /// @param row Focused achievement.
        /// @return Whether BLACK accepted the return.
        bool Confirm(black::FrontEnd& frontEnd, std::size_t row) override;

        /// @param frontEnd Current page owner.
        /// @return Whether the original menu could be reopened.
        bool GoBack(black::FrontEnd& frontEnd) override;

        progress::Catalogue catalogue;          ///< Read-only snapshot for this visit.
        std::string returnPage;                 ///< Owning front end movie.
        foundry::ui::scene::NodeID requirement; ///< Hint below the scrollable list.
        std::optional<std::size_t> shown;       ///< Goal currently shown in the hint.
        std::optional<std::uint64_t> revision;  ///< Revision of the translated values.
    };
}
