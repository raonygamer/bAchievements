#include <achievements/progress/Archive.hpp>
#include <runner/tests/Suite.hpp>

#include <chrono>
#include <cstdio>
#include <format>
#include <fstream>

/// Synthetic slot images owned by this suite.
namespace
{
    using namespace achievements::progress;
    using black::ProfileManager;

    /// Test failures for the current invocation.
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

    /// Private subdirectory of the test build, removed even on an early return.
    class Directory
    {
    public:
        /// Unique location, independent of any installed mod.
        const std::filesystem::path Path = std::filesystem::current_path() / std::format("ledger-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());

        /// Cleans up the suite's output only.
        ~Directory()
        {
            std::error_code error;
            std::filesystem::remove_all(Path, error);
        }
    };

    /// A fresh campaign has no disk slot until the first successful save.
    /// @param earned Combat progress from the first mission.
    void FirstSave(const Ledger& earned)
    {
        Directory directory;
        ProfileManager manager = {};
        manager.SaveName[0] = 'A';
        manager.SelectedSlot = 1;
        manager.Slots[1][0] = std::byte{ 8 };
        manager.CurrentSlot = 1;
        const auto owner = *Profile::Read(&manager);
        manager.CurrentSlot = -1;
        const auto* slots = manager.Slots.front().data();
        {
            Archive archive(directory.Path);
            archive.Save(earned, true);
            Check(!archive.CanSave() && archive.GetSlot() == -1 && archive.GetLedger() == earned, "first mission kept in memory");
            archive.Signing(manager, manager.Slots[1].data());
            Check(!archive.ConfirmFirstSave(owner), "other signed files cannot create a binding");
            archive.Signing(manager, slots);
            archive.Settle(ProfileManager::Work::Failed);
            Check(!archive.ConfirmFirstSave(owner), "failed first save cannot bind");
            manager.SelectedSlot = ProfileManager::SlotCount;
            archive.Signing(manager, slots);
            Check(!archive.ConfirmFirstSave(owner), "invalid destination rejected");
            manager.SelectedSlot = 1;
            archive.Signing(manager, slots);
            archive.Settle(ProfileManager::Work::Done);
            auto other = owner;
            other.Slot = 0;
            Check(!archive.ConfirmFirstSave(other), "another slot cannot receive the first mission");
            other = owner;
            ++other.Revision;
            Check(!archive.ConfirmFirstSave(other), "another image cannot receive the first mission");
            Check(!std::filesystem::exists(directory.Path), "no files before the selected slot is installed");
            manager.CurrentSlot = 1;
            Check(archive.ConfirmFirstSave(*Profile::Read(&manager)) && archive.CanSave(), "exact completed write binds");
            Check(archive.GetSlot() == 1 && !archive.ConfirmFirstSave(owner), "first write binds just once");
        }
        Check(Archive(directory.Path, owner).GetLedger() == earned, "first mission survives the initial save and restart");
    }

    /// @param directory Temporary directory.
    /// @param manager Synthetic save with two populated slots.
    /// @param owner First slot as originally loaded.
    /// @param earned Personal achievement evidence.
    void Saves(const Directory& directory, ProfileManager& manager, Profile owner, const Ledger& earned)
    {
        using Work = ProfileManager::Work;
        auto* const slots = manager.Slots.front().data();
        {
            Archive archive(directory.Path, owner);
            Check(archive.CanSave() && archive.GetLedger() == Ledger{}, "missing file starts an empty writable ledger");
            archive.Save(earned, true);
            manager.Slots[0][1] = std::byte{ 3 };
            archive.Signing(manager, manager.Slots[1].data());
            Check(!archive.Matches(*Profile::Read(&manager)), "unrelated signed sidecar ignored");
            archive.Signing(manager, slots);
            const auto next = *Profile::Read(&manager);
            Check(archive.Matches(owner) && archive.Matches(next), "both images accepted until save completes");
            archive.Settle(Work::Failed);
            Check(archive.Matches(owner) && !archive.Matches(next), "failed save leaves original current");
        }
        Check(Archive(directory.Path, owner).GetLedger() == earned, "failed save retains original on restart");
        Check(Archive(directory.Path, *Profile::Read(&manager)).GetLedger() == Ledger{}, "failed revision rejected on restart");
        {
            Archive archive(directory.Path, owner);
            manager.Slots[0][1] = std::byte{ 4 };
            archive.Signing(manager, slots);
        }
        const auto next = *Profile::Read(&manager);
        Check(Archive(directory.Path, owner).GetLedger() == earned, "interrupted save with original image on disk");
        Check(Archive(directory.Path, next).GetLedger() == Ledger{}, "recovered original retires the pending revision");
        {
            Archive archive(directory.Path, owner);
            archive.Signing(manager, slots);
        }
        Check(Archive(directory.Path, next).GetLedger() == earned, "interrupted save with new image on disk");
        Check(Archive(directory.Path, owner).GetLedger() == Ledger{}, "recovered new revision retires original");
        {
            Archive archive(directory.Path, next);
            manager.Slots[0][2] = std::byte{ 7 };
            archive.Signing(manager, slots);
            archive.Settle(Work::Done);
            Check(!archive.Matches(next) && archive.Matches(*Profile::Read(&manager)), "successful rename follows new image");
        }
        Check(Archive(directory.Path, next).GetLedger() == Ledger{}, "successful save retires the old revision on disk");
        {
            Archive archive(directory.Path, *Profile::Read(&manager));
            Check(archive.GetLedger() == earned, "confirmed save loads with new revision");
            Ledger current = earned;
            black::MissionStatistics score = {};
            for (unsigned kills = 2; kills <= 50; ++kills)
            {
                score.OrdinaryKills = kills;
                if (current.Observe(score))
                    archive.Save(current, false);
            }
        }
        const auto final = *Profile::Read(&manager);
        Check(GetEarned(Archive(directory.Path, final).GetLedger().GetCatalogue()) == 2, "shutdown flushes coalesced personal best");
        Check(Archive(directory.Path, owner).GetLedger() == Ledger{}, "a replaced revision cannot inherit old awards");
        manager.CurrentSlot = 1;
        manager.Slots[1] = manager.Slots[0];
        Check(Archive(directory.Path, *Profile::Read(&manager)).GetLedger() == Ledger{}, "identical bytes in another slot stay independent");
        manager.CurrentSlot = 0;
        manager.SaveName[0] = 'X';
        Check(Archive(directory.Path, *Profile::Read(&manager)).GetLedger() == Ledger{}, "different save containers stay independent");
        manager.SaveName[0] = 'A';
        manager.Slots[0][0] = std::byte{ 42 };
        Check(Archive(directory.Path, *Profile::Read(&manager)).GetLedger() == Ledger{}, "slot reuse resets progress even with the same display name");
        Check(GetEarned(Archive(directory.Path, final).GetLedger().GetCatalogue()) == 2, "checking another operator has no side effects");
    }

    /// Recovers the most recent award even when the disk was unavailable at unlock time.
    /// @param owner Loaded operator.
    /// @param earned Evidence to persist after recovery.
    void Retry(Profile owner, const Ledger& earned)
    {
        Directory directory;
        const auto folder = directory.Path / "records";
        const auto backup = directory.Path / "offline";
        {
            Archive archive(folder, owner);
            std::filesystem::rename(folder, backup);
            archive.Save(earned, true);
            const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (archive.CanSave() && std::chrono::steady_clock::now() < limit)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            Check(!archive.CanSave() && archive.GetLedger() == earned, "failed write retains in-memory award");
            std::filesystem::rename(backup, folder);
        }
        Check(Archive(folder, owner).GetLedger() == earned, "shutdown retries a failed write without another score change");
    }

    /// @param owner Profile whose ledger is damaged.
    /// @param earned Evidence that must never overwrite the unreadable file.
    void Damage(Profile owner, const Ledger& earned)
    {
        Directory directory;
        Archive(directory.Path, owner).Save(earned, true);
        const auto path = std::filesystem::directory_iterator(directory.Path)->path();
        const auto size = std::filesystem::file_size(path);
        const auto damage = [&](const char* label)
        {
            const auto length = std::filesystem::file_size(path);
            {
                Archive archive(directory.Path, owner);
                Check(archive.CanSave() && archive.GetLedger() == Ledger{}, label);
                Check(!std::filesystem::exists(path), "damaged data moved aside");
                archive.Save(earned, true);
            }
            Check(Archive(directory.Path, owner).GetLedger() == earned, "recovered file accepts fresh progress");
            bool preserved = false;
            for (const auto& entry : std::filesystem::directory_iterator(directory.Path))
                if (entry.path().extension() == ".damaged" && entry.file_size() == length)
                    preserved = true;
            Check(preserved, "original damaged file preserved");
        };
        {
            std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
            file.seekg(-1, std::ios::end);
            const auto prior = file.get();
            file.seekp(-1, std::ios::end);
            file.put(static_cast<char>(prior ^ 1));
        }
        damage("damaged checksum withheld");
        std::filesystem::resize_file(path, size / 2);
        damage("short record withheld");
        std::filesystem::resize_file(path, size + 1);
        damage("oversized record withheld");
        {
            std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
            file.seekp(3);
            file.put(2);
        }
        {
            Archive archive(directory.Path, owner);
            Check(!archive.CanSave() && archive.GetLedger() == Ledger{}, "newer file version protected");
            archive.Save(earned, true);
        }
        Check(std::filesystem::file_size(path) == size, "newer file remains in place");
        Check(!Archive(path, owner).CanSave(), "storage unavailable when directory is a file");
    }
}

/// @return Nonzero if any storage invariant failed.
static int Run()
{
    Directory directory;
    ProfileManager manager = {};
    manager.SaveName[0] = 'A';
    Check(!Profile::Read(nullptr) && !Profile::Read(&manager), "absent manager or empty slot");
    manager.CurrentSlot = -1;
    Check(!Profile::Read(&manager), "unsaved profile");
    manager.CurrentSlot = ProfileManager::SlotCount;
    Check(!Profile::Read(&manager), "invalid slot");
    manager.CurrentSlot = 0;
    manager.Slots[0][0] = std::byte{ 1 };
    const auto owner = Profile::Read(&manager);
    if (!owner)
        return 1;
    Ledger earned;
    black::MissionStatistics score = {};
    score.OrdinaryKills = 1;
    earned.Observe(score);
    FirstSave(earned);
    Saves(directory, manager, *owner, earned);
    Damage(*owner, earned);
    Retry(*owner, earned);
    return Failures ? 1 : 0;
}

/// Registers this suite with the runner test driver.
static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
