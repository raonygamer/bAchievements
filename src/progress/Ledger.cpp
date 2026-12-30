#include <achievements/progress/Ledger.hpp>

#include <algorithm>
#include <bit>

namespace achievements::progress
{
    /// Goals tied to the campaign order and the native mission counters.
    namespace
    {
        /// Campaign selector order, which places Naszran Town before Naszran Foundry.
        ///
        /// @note The indices in black::CampaignProgress::Missions are positions in black::Mission::Levels.
        constexpr std::array<std::string_view, black::Mission::Count> Missions = {
            "bachievements/veblensk",
            "bachievements/treneska",
            "bachievements/town",
            "bachievements/foundry",
            "bachievements/tivliz",
            "bachievements/vratska",
            "bachievements/graznei",
            "bachievements/spetriniv",
        };

        static_assert(black::Mission::Count == 8 && black::DifficultyCount == 4);
        constexpr auto Hard = static_cast<std::size_t>(black::Difficulty::Hard);         ///< Profile row for Hard.
        constexpr auto BlackOps = static_cast<std::size_t>(black::Difficulty::BlackOps); ///< Profile row for Black Ops.
        constexpr unsigned KillTarget = 50;                                              ///< Body count needed in one mission.
        constexpr unsigned HeadshotTarget = 12;                                          ///< Headshot kills needed in one mission.
        constexpr unsigned StreakTarget = 4;                                             ///< First chain BLACK records.
        constexpr unsigned IntelTarget = 5;                                              ///< Pieces of intel in one mission.
        constexpr unsigned ObjectiveTarget = 8;                                          ///< Optional objectives in one mission.
        constexpr unsigned CategoryTarget = 4;                                           ///< Blackmail, intel, recon and armament.

        /// Retains only progress visible in the list, so a finished goal stops scheduling writes.
        ///
        /// @param best Stored result for this operator.
        /// @param current Value reported by BLACK.
        /// @param target Threshold of the last achievement using this statistic.
        void Improve(std::uint8_t& best, unsigned current, unsigned target) noexcept
        {
            best = static_cast<std::uint8_t>(std::max<unsigned>(best, std::min(current, target)));
        }
    }

    unsigned GetEarned(const Catalogue& entries) noexcept
    {
        return static_cast<unsigned>(std::ranges::count_if(entries, &Achievement::IsEarned));
    }

    bool Ledger::Observe(const black::CampaignProgress& profile) noexcept
    {
        const auto before = *this;
        for (std::size_t difficulty = 0; difficulty < completed.size(); ++difficulty)
        {
            for (std::size_t index = 0; index < Missions.size(); ++index)
            {
                const auto& mission = profile.Missions[difficulty][index];
                const bool met = mission.Result == black::MissionResult::TargetMet;
                if (mission.Unlocked != 1 || (!met && mission.Result != black::MissionResult::Completed))
                    continue;
                const auto bit = static_cast<std::uint8_t>(1u << index);
                completed[difficulty] |= bit;
                if (met && difficulty == Hard)
                    hard |= bit;
                if (met && difficulty == BlackOps)
                    blackOps |= bit;
            }
        }
        return before != *this;
    }

    bool Ledger::Observe(const black::MissionStatistics& score) noexcept
    {
        using Stats = black::MissionStatistics;
        const auto before = *this;
        const unsigned total = score.GetKills();
        Improve(kills, total, KillTarget);
        Improve(headshots, std::min<unsigned>(score.Headshots, score.SpecialKills), HeadshotTarget);
        if (score.BestStreak >= 4 && static_cast<unsigned>(score.BestStreak) <= total)
            Improve(streak, score.BestStreak, StreakTarget);

        const auto& counts = score.Counts;
        const unsigned recon = counts[Stats::Recon] != 0;
        const unsigned armament = counts[Stats::Armament] != 0;
        Improve(intel, counts[Stats::Intel], IntelTarget);
        Improve(objectives, counts[Stats::Blackmail] + counts[Stats::Intel] + recon + armament, ObjectiveTarget);
        Improve(categories, (counts[Stats::Blackmail] != 0) + (counts[Stats::Intel] != 0) + recon + armament, CategoryTarget);
        return before != *this;
    }

    Catalogue Ledger::GetCatalogue() const noexcept
    {
        std::uint8_t cleared = 0;
        unsigned runs = 0;
        for (const auto row : completed)
        {
            cleared |= row;
            runs += std::popcount(row);
        }

        Catalogue entries = {};
        std::size_t index = 0;
        for (const auto key : Missions)
        {
            const bool done = (cleared & (1u << index)) != 0;
            entries[index++] = { key, done, 1 };
        }
        entries[index++] = { "bachievements/campaign", static_cast<unsigned>(std::popcount(cleared)), Missions.size() };
        entries[index++] = { "bachievements/hard", static_cast<unsigned>(std::popcount(hard)), Missions.size() };
        entries[index++] = { "bachievements/black_ops", static_cast<unsigned>(std::popcount(blackOps)), Missions.size() };
        entries[index++] = { "bachievements/clearance", runs, Missions.size() * black::DifficultyCount };
        entries[index++] = { "bachievements/contact", kills != 0, 1 };
        entries[index++] = { "bachievements/army", kills, KillTarget };
        entries[index++] = { "bachievements/marksman", headshots, HeadshotTarget };
        entries[index++] = { "bachievements/chain", streak, StreakTarget };
        entries[index++] = { "bachievements/trail", intel, IntelTarget };
        entries[index++] = { "bachievements/cleanup", objectives, ObjectiveTarget };
        entries[index++] = { "bachievements/sweep", categories, CategoryTarget };
        const auto earned = std::ranges::count_if(entries.begin(), entries.begin() + index, &Achievement::IsEarned);
        entries[index] = { "bachievements/dossier", static_cast<unsigned>(earned), entries.size() - 1 };
        return entries;
    }

    bool Ledger::IsValid() const noexcept
    {
        return !(hard & ~completed[Hard]) && !(blackOps & ~completed[BlackOps]) && kills <= KillTarget &&
               headshots <= HeadshotTarget && headshots <= kills && (streak == 0 || streak == StreakTarget) && streak <= kills &&
               intel <= IntelTarget && objectives <= ObjectiveTarget && categories <= CategoryTarget && intel <= objectives && categories <= objectives;
    }
}
