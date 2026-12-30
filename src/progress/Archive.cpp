#include <achievements/progress/Archive.hpp>

#include <foundry/Logger.hpp>
#include <foundry/io/BinaryReader.hpp>
#include <foundry/io/BinaryWriter.hpp>
#include <foundry/io/MemoryStream.hpp>

#include <algorithm>
#include <bit>
#include <format>
#include <fstream>
#include <span>

namespace achievements::progress
{
    /// Versioned little-endian representation of a single ledger.
    namespace
    {
        using foundry::Logger;
        using foundry::io::MemoryStream;
        using Clock = std::chrono::steady_clock; ///< Monotonic clock for coalesced writes.

        /// Fixed byte representation with no native padding.
        using Evidence = std::array<std::uint8_t, 12>;
        static_assert(sizeof(Evidence) == sizeof(Ledger) && std::has_unique_object_representations_v<Ledger>);
        /// Format ID and version. Newer formats are left untouched.
        constexpr std::array<std::uint8_t, 4> Header = { 'B', 'A', 'C', 1 };
        /// Header, group, slot, two revisions, evidence and a checksum.
        using Buffer = std::array<std::uint8_t, Header.size() + 8 + 4 + 8 + 8 + sizeof(Evidence) + 8>;

        /// Stable FNV-1a fingerprint for matching opaque revisions and detecting damaged records.
        /// @param bytes Complete sequence to identify.
        /// @return Nonzero identifier, reserving zero for an absent revision.
        std::uint64_t Fingerprint(std::span<const std::byte> bytes) noexcept
        {
            std::uint64_t value = 14695981039346656037ull;
            for (const auto byte : bytes)
            {
                value ^= std::to_integer<unsigned>(byte);
                value *= 1099511628211ull;
            }
            return value ? value : 1;
        }

        /// @param record Validated host data to store.
        /// @return Serialized copy with the checksum over all preceding bytes.
        Buffer Encode(const Record& record) noexcept
        {
            Buffer bytes = {};
            auto stream = MemoryStream::Writable(bytes);
            foundry::io::BinaryWriter writer(stream);
            writer.Write(Header);
            writer.Write(record.Owner.Group);
            writer.Write(record.Owner.Slot);
            writer.Write(record.Owner.Revision);
            writer.Write(record.Pending);
            writer.Write(std::bit_cast<Evidence>(record.Results));
            writer.Write(Fingerprint(std::as_bytes(stream.GetBytes())));
            return bytes;
        }

        /// @param bytes Exactly one record from disk.
        /// @return Validated record or nothing for damage or an unsupported version.
        std::optional<Record> Decode(const Buffer& bytes) noexcept
        {
            MemoryStream stream(bytes);
            foundry::io::BinaryReader reader(stream);
            Record record = {};
            Evidence evidence = {};
            std::array<std::uint8_t, Header.size()> header = {};
            std::uint64_t checksum = 0;
            if (!reader.Read(header) || header != Header || !reader.Read(record.Owner.Group) || !reader.Read(record.Owner.Slot) ||
                !reader.Read(record.Owner.Revision) || !reader.Read(record.Pending) || !reader.Read(evidence))
                return std::nullopt;
            const auto expected = Fingerprint(std::as_bytes(stream.GetBytes()));
            if (!reader.Read(checksum) || checksum != expected || reader.GetRemaining() != 0)
                return std::nullopt;
            record.Results = std::bit_cast<Ledger>(evidence);
            if (!record.Results.IsValid())
                return std::nullopt;
            return record;
        }

        /// @param manager Active profile manager.
        /// @param slot Selected write destination or slot already in play.
        /// @return The exact revision of a populated slot, or nothing for invalid data.
        std::optional<Profile> Identify(const black::ProfileManager& manager, std::int32_t slot) noexcept
        {
            if (slot < 0 || static_cast<std::size_t>(slot) >= manager.Slots.size())
                return std::nullopt;
            const auto& name = manager.SaveName;
            const auto end = std::ranges::find(name, '\0');
            const auto& image = manager.Slots[slot];
            if (end == name.begin() || end == name.end() || std::ranges::all_of(image, [](auto byte)
            {
                return byte == std::byte{};
            }))
                return std::nullopt;
            return Profile{ Fingerprint(std::as_bytes(std::span(name.begin(), end))), slot, Fingerprint(image) };
        }
    }

    std::optional<Profile> Profile::Read(const black::ProfileManager* manager) noexcept
    {
        return manager ? Identify(*manager, manager->CurrentSlot) : std::nullopt;
    }

    bool Profile::IsSameSlot(const Profile& other) const noexcept
    {
        return Group == other.Group && Slot == other.Slot;
    }

    bool Record::Matches(const Profile& loaded) const noexcept
    {
        return Owner.IsSameSlot(loaded) && loaded.Revision != 0 && (loaded.Revision == Owner.Revision || loaded.Revision == Pending);
    }

    Archive::Archive(const std::filesystem::path& directory) :
        file(directory),
        current{ { 0, -1, 0 }, 0, {} }
    {
    }

    Archive::Archive(const std::filesystem::path& directory, Profile profile) :
        Archive(directory)
    {
        Open(profile);
    }

    bool Archive::ConfirmFirstSave(const Profile& profile)
    {
        if (!firstSave || !firstSave->IsSameSlot(profile) || firstSave->Revision != profile.Revision)
            return false;
        Open(profile);
        firstSave.reset();
        Logger::Info("ledger: bound new operator slot={} earned={}", profile.Slot, GetEarned(current.Results.GetCatalogue()));
        return true;
    }

    void Archive::Open(Profile profile)
    {
        current.Owner = profile;
        const auto directory = file;
        file /= std::format("{:016x}-{}.bin", profile.Group, profile.Slot);
        std::error_code error;
        if (std::filesystem::create_directories(directory, error))
            std::filesystem::permissions(directory, std::filesystem::perms::owner_all, error);
        bool recovered = false;
        if (error || !Load(recovered))
        {
            Logger::Warn("ledger: storage unavailable, slot={}", profile.Slot);
            return;
        }
        try
        {
            writer = std::thread(&Archive::Run, this);
            writable = true;
            if (recovered || firstSave)
                Enqueue(true);
        }
        catch (const std::system_error& failure)
        {
            Logger::Warn("ledger: writer start failed: {}", failure.what());
        }
    }

    Archive::~Archive()
    {
        if (!writer.joinable())
            return;
        {
            const std::lock_guard lock(mutex);
            stopping = true;
        }
        changed.notify_one();
        writer.join();
    }

    bool Archive::Load(bool& recovered)
    {
        std::error_code error;
        if (!std::filesystem::exists(file, error))
            return !error;
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(file, error)))
            return false;
        Buffer bytes = {};
        std::ifstream input(file, std::ios::binary);
        if (!input)
            return false;
        input.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
        const auto count = static_cast<std::size_t>(input.gcount());
        const bool exact = count == bytes.size() && input.peek() == std::char_traits<char>::eof();
        if (input.bad() || (input.fail() && !input.eof()))
            return false;
        input.close();
        if (count >= Header.size() && std::equal(Header.begin(), Header.end() - 1, bytes.begin()) && bytes[Header.size() - 1] != Header.back())
            return false;
        if (const auto record = exact ? Decode(bytes) : std::nullopt)
        {
            if (!firstSave && record->Matches(current.Owner))
            {
                current.Results = record->Results;
                recovered = record->Pending != 0;
            }
            return record->Owner.IsSameSlot(current.Owner);
        }
        auto backup = file;
        backup += std::format(".{}.damaged", Clock::now().time_since_epoch().count());
        if (std::filesystem::exists(backup, error) || error)
            return false;
        std::filesystem::rename(file, backup, error);
        if (error)
            return false;
        Logger::Warn("ledger: damaged file preserved, slot={}", current.Owner.Slot);
        return true;
    }

    void Archive::Save(const Ledger& ledger, bool immediate)
    {
        current.Results = ledger;
        Enqueue(immediate);
    }

    void Archive::Signing(const black::ProfileManager& manager, const std::byte* image)
    {
        if (image != manager.Slots.front().data() || manager.CurrentSlot != current.Owner.Slot)
            return;
        if (current.Owner.Slot == -1)
        {
            firstSave = Identify(manager, manager.SelectedSlot);
            return;
        }
        const auto next = Profile::Read(&manager);
        if (!next || !next->IsSameSlot(current.Owner) || current.Matches(*next))
            return;
        current.Pending = next->Revision;
        Enqueue(true);
    }

    void Archive::Settle(black::ProfileManager::Work result)
    {
        using Work = black::ProfileManager::Work;
        if (result == Work::Failed)
            firstSave.reset();
        if (!current.Pending || (result != Work::Done && result != Work::Failed))
            return;
        if (result == Work::Done)
            current.Owner.Revision = current.Pending;
        current.Pending = 0;
        Enqueue(true);
    }

    void Archive::Enqueue(bool immediate)
    {
        if (!writable)
            return;
        {
            const std::lock_guard lock(mutex);
            const auto next = Clock::now() + std::chrono::seconds(immediate ? 0 : 1);
            if (!queued || next < deadline)
                deadline = next;
            queued = current;
        }
        changed.notify_one();
    }

    void Archive::Run()
    {
        std::unique_lock lock(mutex);
        for (;;)
        {
            changed.wait(lock, [this]
            {
                return stopping || queued.has_value();
            });
            if (!queued)
                return;
            while (!stopping && Clock::now() < deadline)
            {
                const auto until = deadline;
                changed.wait_until(lock, until);
            }
            const Record snapshot = *queued;
            const bool final = stopping;
            queued.reset();
            lock.unlock();
            bool saved = false;
            try
            {
                saved = Write(snapshot);
            }
            catch (const std::exception&)
            {
                // A host path conversion may throw even when file operations use error codes.
            }
            const bool failedPreviously = failed.exchange(!saved);
            if (!saved && !failedPreviously)
                Logger::Warn("ledger: write failed, slot={}", snapshot.Owner.Slot);
            lock.lock();
            if (!saved && !queued && !final)
            {
                // A later improvement replaces this copy. Shutdown drains it once without waiting.
                queued = snapshot;
                deadline = Clock::now() + std::chrono::seconds(15);
            }
        }
    }

    bool Archive::Write(const Record& snapshot) const
    {
        const auto bytes = Encode(snapshot);
        auto temporary = file;
        temporary += std::format(".{}.tmp", Clock::now().time_since_epoch().count());
        std::ofstream output(temporary, std::ios::binary);
        if (!output)
            return false;
        std::error_code error;
        std::filesystem::permissions(temporary, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, error);
        if (!error)
            output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        output.close();
        if (output && !error)
        {
            std::filesystem::rename(temporary, file, error);
            if (!error)
                return true;
        }
        std::filesystem::remove(temporary, error);
        return false;
    }
}
