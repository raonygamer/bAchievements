#pragma once

#include <foundry/black/Objective.hpp>
#include <foundry/black/Profile.hpp>

#include <array>
#include <cstdint>
#include <string_view>

/// Evidence credited to a single BLACK operator.
namespace achievements::progress
{
    /// One goal and its current progress in the native menu and notification queue.
    struct Achievement
    {
        std::string_view Key; ///< Translation key. Append _goal to obtain the requirement.
        unsigned Progress;    ///< Best result, capped at Target.
        unsigned Target;      ///< Amount needed for the award.

        /// @return True once all conditions are met.
        constexpr bool IsEarned() const noexcept
        {
            return Progress >= Target;
        }
    };

    /// Menu order, ending with the award for collecting everything else.
    using Catalogue = std::array<Achievement, 20>;

    /// @param entries A snapshot from Ledger::GetCatalogue.
    /// @return Number of achievements unlocked.
    unsigned GetEarned(const Catalogue& entries) noexcept;

    /// Monotonic campaign results and single-mission personal bests.
    ///
    /// Reading the same score after a replay, a checkpoint restore or another frame can never add it twice.
    /// The representation has only byte-sized fields so the storage version can persist it without padding.
    class Ledger
    {
    public:
        /// Incorporates the best results across all native difficulties.
        ///
        /// @note BLACK's Operator Profile requires a playable mission with a result above Attempted.
        ///       Only TargetMet earns the difficulty mark in LevelSelect. See black::MissionResult.
        /// @param profile The live campaign after a profile load or mission report.
        /// @return Whether any evidence improved.
        bool Observe(const black::CampaignProgress& profile) noexcept;

        /// Incorporates the game's current local score without retaining guest pointers.
        ///
        /// @note RecordKill accounts for flagged kills only once and records streaks from four.
        ///       BLACK's results count Recon and Armament once per mission. See black::MissionStatistics.
        /// @param score Counters of a loaded campaign mission.
        /// @return Whether any personal best improved.
        bool Observe(const black::MissionStatistics& score) noexcept;

        /// @return Goals in display order with the current operator's best results.
        Catalogue GetCatalogue() const noexcept;

        /// @return False for impossible combinations or out-of-range stored counters.
        bool IsValid() const noexcept;

        /// @param other Another snapshot.
        /// @return Whether both snapshots hold the same evidence.
        bool operator==(const Ledger& other) const noexcept = default;

    private:
        /// One bit per position in BLACK's campaign selector, grouped by difficulty.
        std::array<std::uint8_t, black::DifficultyCount> completed = {};
        std::uint8_t hard = 0;       ///< Missions meeting the Hard objective target.
        std::uint8_t blackOps = 0;   ///< Missions meeting the Black Ops objective target.
        std::uint8_t kills = 0;      ///< Highest mission body count.
        std::uint8_t headshots = 0;  ///< Most headshot kills in one mission.
        std::uint8_t streak = 0;     ///< Longest recorded chain.
        std::uint8_t intel = 0;      ///< Most intel items recovered together.
        std::uint8_t objectives = 0; ///< Best optional objective total, excluding destruction.
        std::uint8_t categories = 0; ///< Distinct optional categories in a single mission.
    };
}
