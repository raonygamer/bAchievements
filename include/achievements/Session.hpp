#pragma once

#include <achievements/progress/Archive.hpp>
#include <achievements/ui/NotificationQueue.hpp>

#include <foundry/I18n.hpp>
#include <foundry/events/EventBus.hpp>
#include <foundry/ui/screens/TitleMenu.hpp>

#include <array>
#include <filesystem>
#include <memory>
#include <optional>

namespace foundry
{
    struct ModContext;
}

/// Local BLACK campaign and combat achievements.
namespace achievements
{
    /// Connects the selected operator, native menu builders and the local mission score.
    /// @note Called exclusively on the title thread between startup and shutdown.
    class Session
    {
    public:
        /// Registers native menu extensions, then waits for a loaded operator.
        /// @param context Runtime package, storage and text services.
        explicit Session(const foundry::ModContext& context);

        /// Drops queued notifications and flushes the active file before unload.
        ~Session();

        /// @return Whether the package supplied its labels and all subscriptions succeeded.
        bool IsReady() const noexcept;

        /// Observes the local score once per rendered frame, after BLACK has assigned credit.
        /// @note The World::LoadState value from USA 0x1EE73E excludes partially loaded worlds.
        void Update();

        /// @param image Buffer BLACK has just prepared for a write.
        void Signing(const std::byte* image);

    private:
        /// Resolves the operator when entering a campaign menu and silently restores existing results.
        /// @param newOperator True at the initial Start Mission menu, before BLACK offers to save.
        void SelectProfile(bool newOperator = false);

        /// Leaves an operator without carrying a notice or a high score into the next one.
        void Reset();

        /// @param announce False when importing an existing campaign for the first time.
        void ObserveCampaign(bool announce);

        /// Commits an improved snapshot and queues notifications only for newly crossed thresholds.
        /// @param next New evidence for the current operator.
        /// @param announce Whether the awards were earned on this visit.
        void Apply(const progress::Ledger& next, bool announce);

        /// @return The active operator's catalogue or a locked preview when no profile is loaded.
        progress::Catalogue GetCatalogue() const noexcept;

        /// Inserts a menu link and restores keyboard or controller focus after leaving it.
        /// @param buttons Editable native menu.
        /// @param focus Initial selection in the completed button list.
        /// @param paused True for the in-game menu.
        void AddButton(std::vector<foundry::ui::screens::MenuButton>& buttons, std::size_t& focus, bool paused);

        std::filesystem::path directory;                                      ///< Private folder on the selected virtual disk.
        std::unique_ptr<foundry::I18n::Source> texts;                         ///< Registered translations, detached at shutdown.
        std::optional<progress::Archive> archive;                             ///< Current operator, including an unsaved first mission.
        ui::NotificationQueue notifications;                                  ///< At most one visible unlock.
        std::optional<bool> returnToPause;                                    ///< Menu that launched the visible achievement page.
        std::array<foundry::events::EventBus::Subscription, 6> subscriptions; ///< Withdrawn before their captures.
    };
}
