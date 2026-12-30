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
    }

    std::optional<Profile> Profile::Read(const black::ProfileManager* manager) noexcept
    {
        if (!manager || manager->CurrentSlot < 0 || static_cast<std::size_t>(manager->CurrentSlot) >= manager->Slots.size())
            return std::nullopt;
        const auto& name = manager->SaveName;
        const auto end = std::ranges::find(name, '\0');
        const auto& image = manager->Slots[manager->CurrentSlot];
        if (end == name.begin() || end == name.end() || std::ranges::all_of(image, [](auto byte)
        {
            return byte == std::byte{};
        }))
            return std::nullopt;
        return Profile{ Fingerprint(std::as_bytes(std::span(name.begin(), end))), manager->CurrentSlot, Fingerprint(image) };
    }

    bool Profile::IsSameSlot(const Profile& other) const noexcept
    {
        return Group == other.Group && Slot == other.Slot;
    }

    bool Record::Matches(const Profile& loaded) const noexcept
    {
        return Owner.IsSameSlot(loaded) && loaded.Revision != 0 && (loaded.Revision == Owner.Revision || loaded.Revision == Pending);
    }

    Archive::Archive(const std::filesystem::path& directory, Profile profile) :
        file(directory / std::format("{:016x}-{}.bin", profile.Group, profile.Slot)),
        current{ profile, 0, {} }
    {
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
            if (recovered)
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
            if (record->Matches(current.Owner))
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
        const auto next = Profile::Read(&manager);
        if (!next || !next->IsSameSlot(current.Owner) || current.Matches(*next))
            return;
        current.Pending = next->Revision;
        Enqueue(true);
    }

    void Archive::Settle(black::ProfileManager::Work result)
    {
        using Work = black::ProfileManager::Work;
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
            if (immediate)
                deadline = Clock::now();
            else if (!queued)
                deadline = Clock::now() + std::chrono::seconds(1);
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
            queued.reset();
            lock.unlock();
            try
            {
                if (Write(snapshot))
                    failed = false;
                else if (!failed.exchange(true))
                    Logger::Warn("ledger: write failed, slot={}", snapshot.Owner.Slot);
            }
            catch (const std::exception&)
            {
                failed = true;
            }
            lock.lock();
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
        output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        output.close();
        std::error_code error;
        if (output)
        {
            std::filesystem::permissions(temporary, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, error);
            if (!error)
                std::filesystem::rename(temporary, file, error);
            if (!error)
                return true;
        }
        std::filesystem::remove(temporary, error);
        return false;
    }
}
