#include <achievements/progress/Ledger.hpp>
#include <runner/tests/Suite.hpp>

#include <algorithm>
#include <cstdio>
#include <set>

/// Fixtures limited to the public score and profile types.
namespace
{
    using namespace achievements::progress;
    using black::Difficulty;
    using black::MissionResult;
    using Stats = black::MissionStatistics; ///< Score for one mission in progress.

    /// Number of checks that failed in this run.
    int Failures = 0;

    /// @param passed Expected condition.
    /// @param what Contract checked.
    void Check(bool passed, const char* what)
    {
        if (!passed)
        {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++Failures;
        }
    }

    /// @param record Operator under test.
    /// @param key Stable catalogue key.
    /// @return Current progress, or an out-of-range value on a missing key.
    unsigned Progress(const Ledger& record, std::string_view key)
    {
        const auto entries = record.GetCatalogue();
        const auto found = std::ranges::find(entries, key, &Achievement::Key);
        Check(found != entries.end(), "goal in catalogue");
        return found == entries.end() ? 999u : found->Progress;
    }

    /// Verifies campaign order, eligibility and the difference between completion and targets.
    /// @param record Ledger receiving the campaign evidence.
    void Campaign(Ledger& record)
    {
        black::CampaignProgress profile = {};
        auto& easy = profile.Missions[static_cast<std::size_t>(Difficulty::Easy)];
        auto& hard = profile.Missions[static_cast<std::size_t>(Difficulty::Hard)];
        easy[0].Result = MissionResult::Completed;
        easy[1].Unlocked = 1;
        easy[1].Result = MissionResult::Attempted;
        easy[2].Unlocked = 1;
        easy[2].Result = static_cast<MissionResult>(3);
        Check(!record.Observe(profile), "locked, attempted and invalid missions give no credit");
        easy[2].Result = MissionResult::Completed;
        hard[2] = easy[2];
        Check(record.Observe(profile) && !record.Observe(profile), "repeated results are idempotent");
        Check(Progress(record, "bachievements/town") == 1 && Progress(record, "bachievements/foundry") == 0, "third mission uses selector order");
        Check(Progress(record, "bachievements/campaign") == 1 && Progress(record, "bachievements/clearance") == 2, "distinct missions and difficulty combinations");
        Check(Progress(record, "bachievements/hard") == 0, "unmet targets excluded");
        hard[2].Result = MissionResult::TargetMet;
        Check(record.Observe(profile) && Progress(record, "bachievements/hard") == 1, "improved result credits target");
        profile = {};
        Check(!record.Observe(profile), "rollback retains earned mission marks");

        for (auto& row : profile.Missions)
        {
            for (auto& mission : row)
            {
                mission.Unlocked = 1;
                mission.Result = MissionResult::TargetMet;
            }
        }
        Check(record.Observe(profile) && GetEarned(record.GetCatalogue()) == 12, "all campaign awards earned");
    }

    /// Exercises category scoring, high water marks and a final double unlock.
    /// @param record Completed campaign.
    void Combat(Ledger& record)
    {
        Stats score = {};
        score.OrdinaryKills = 7;
        score.SpecialKills = 5;
        score.Headshots = 3;
        score.BestStreak = 3;
        score.Counts[Stats::Primary] = 2;
        score.Counts[Stats::Destruction] = 6;
        score.Counts[Stats::Recon] = 2;
        score.Counts[Stats::Armament] = 3;
        Check(record.Observe(score) && !record.Observe(score), "duplicate frames do not accumulate");
        Check(Progress(record, "bachievements/contact") == 1 && Progress(record, "bachievements/army") == 12, "native body count");
        Check(Progress(record, "bachievements/marksman") == 3 && Progress(record, "bachievements/chain") == 0, "headshots are a subset and chains start at four");
        Check(Progress(record, "bachievements/cleanup") == 2, "recon and armament count once, primary and destruction excluded");
        score = {};
        score.Counts[Stats::Blackmail] = 2;
        score.Counts[Stats::Intel] = 4;
        Check(record.Observe(score) && Progress(record, "bachievements/sweep") == 2, "categories cannot combine across missions");
        Check(Progress(record, "bachievements/army") == 12 && Progress(record, "bachievements/cleanup") == 6, "checkpoint preserves personal bests");
        score.OrdinaryKills = 44;
        score.SpecialKills = 12;
        score.Headshots = 12;
        score.BestStreak = 5;
        score.Counts[Stats::Intel] = 6;
        Check(record.Observe(score) && GetEarned(record.GetCatalogue()) == 18, "all but sweep and dossier");
        score.Counts[Stats::Recon] = 1;
        score.Counts[Stats::Armament] = 1;
        Check(record.Observe(score) && record.IsValid(), "all goals valid");
        Check(GetEarned(record.GetCatalogue()) == Catalogue{}.size(), "last goal completes the dossier");
        score.OrdinaryKills = 300;
        score.BestStreak = 25;
        score.Counts[Stats::Intel] = 10;
        Check(!record.Observe(score), "saturated goals stop writing");
    }
}

/// @return Nonzero on a failed check.
static int Run()
{
    using namespace achievements::progress;
    Ledger record;
    const auto entries = record.GetCatalogue();
    Check(record.IsValid() && GetEarned(entries) == 0, "new operator earns nothing");
    std::set<std::string_view> keys;
    for (const auto& entry : entries)
        Check(!entry.Key.empty() && keys.insert(entry.Key).second && entry.Target, "unique nonempty achievement");
    Campaign(record);
    Combat(record);
    return Failures ? 1 : 0;
}

/// Registers this suite with the runner test driver.
static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
