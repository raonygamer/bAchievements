#pragma once

#include <achievements/progress/Ledger.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>

namespace achievements::progress
{
    /// Identity of a saved operator on the selected virtual disk, independent of the displayed player name.
    struct Profile
    {
        std::uint64_t Group;    ///< Fingerprint of the save container's name.
        std::int32_t Slot;      ///< Loaded slot in that container.
        std::uint64_t Revision; ///< Fingerprint of the opaque slot image, including BLACK's save time.

        /// @param manager Active profile manager, or null during initialization.
        /// @return The selected operator, or nothing for an unsaved, empty or invalid slot.
        /// @note The boot load installs CurrentSlot only after applying the image at USA 0x1FF1B6.
        ///       A new profile does so after its successful write at 0x204700. See black::ProfileManager.
        static std::optional<Profile> Read(const black::ProfileManager* manager) noexcept;

        /// @param other A loaded or newly prepared revision.
        /// @return Whether both images belong to the same container and slot.
        bool IsSameSlot(const Profile& other) const noexcept;
    };

    /// The private record copied to the writer. No player name or save bytes leave the game.
    struct Record
    {
        Profile Owner;             ///< Last confirmed image of this operator.
        std::uint64_t Pending = 0; ///< Second eligible image while BLACK saves.
        Ledger Results;            ///< Only the achievement evidence for this operator.

        /// @param loaded Operator selected by BLACK.
        /// @return True for this exact saved revision or its pending successor.
        bool Matches(const Profile& loaded) const noexcept;
    };

    /// A single operator's file and bounded write queue.
    ///
    /// Loading a profile reads one fixed-size record at the menu. During gameplay updates replace
    /// one pending copy and never wait on file access. The writer uses only host-owned data.
    /// @note Call on the title thread. Destroy at profile change or after the title has stopped.
    class Archive
    {
    public:
        /// Tracks a new operator in memory until BLACK offers its first save after a mission.
        /// @param directory Mod-owned folder under this launch's hard disk.
        explicit Archive(const std::filesystem::path& directory);

        /// @param directory Mod-owned folder under this launch's hard disk.
        /// @param profile Operator selected by BLACK.
        Archive(const std::filesystem::path& directory, Profile profile);

        /// Flushes the latest snapshot and joins the writer before the next operator can load.
        ~Archive();

        /// Each file has one writer.
        Archive(const Archive&) = delete;
        /// Keeps the writer bound to the original file.
        Archive& operator=(const Archive&) = delete;

        /// @param profile Image selected on the next menu visit.
        /// @return Whether it still belongs to this session.
        bool Matches(const Profile& profile) const noexcept
        {
            return current.Matches(profile);
        }

        /// Binds a new operator only when BLACK selects the exact image it just wrote.
        /// @param profile Newly installed profile from Profile::Read.
        /// @return False for a different or failed write, or an already bound archive.
        /// @note BLACK stages SelectedSlot at USA 0x204651. It becomes CurrentSlot at 0x204700 only
        ///       after the native save has completed successfully.
        bool ConfirmFirstSave(const Profile& profile);

        /// @return Current operator's slot index or -1 before the initial save.
        std::int32_t GetSlot() const noexcept
        {
            return current.Owner.Slot;
        }

        /// @return Most recent snapshot, initially restored from disk.
        const Ledger& GetLedger() const noexcept
        {
            return current.Results;
        }

        /// @return True if a successful write is possible and the last write did not fail.
        bool CanSave() const noexcept
        {
            return writable && !failed.load();
        }

        /// Records changed evidence, coalescing ordinary progress for up to one second.
        /// @param ledger New evidence.
        /// @param immediate True on an unlock, to wake the writer immediately.
        void Save(const Ledger& ledger, bool immediate);

        /// Follows a native save or rename without intercepting BLACK's file I/O.
        /// @param manager Active manager.
        /// @param image Buffer passed to BLACK's profile signing function.
        /// @note BLACK signs the complete Slots buffer before writing it at USA 0x1F712C.
        ///       Signatures of other buffers, including other mods' data, are unrelated.
        void Signing(const black::ProfileManager& manager, const std::byte* image);

        /// Advances the confirmed revision only after BLACK finishes the write.
        /// @param result Current stage of the profile manager.
        void Settle(black::ProfileManager::Work result);

    private:
        /// Opens the selected file and starts its writer once BLACK has confirmed ownership.
        /// @param profile Operator selected by BLACK.
        void Open(Profile profile);

        /// Restores only a validated file belonging to this revision.
        /// Preserves damaged data alongside its replacement.
        /// @param recovered Set when BLACK's loaded image resolves a previously interrupted save.
        /// @return False for access errors, newer formats or an unsuccessful backup.
        bool Load(bool& recovered);

        /// Replaces the pending snapshot and wakes a sleeping writer.
        /// @param immediate Skip the coalescing interval even if an ordinary write is already pending.
        void Enqueue(bool immediate);

        /// Retries a failed snapshot after a delay unless superseded. Shutdown makes a final attempt
        /// immediately and never loops on a persistent error.
        void Run();

        /// Writes a sibling temporary file and replaces the previous file only after a successful close.
        /// @param snapshot Immutable copy of the title-thread state.
        /// @return True after replacement, false with the previous file intact.
        bool Write(const Record& snapshot) const;

        std::filesystem::path file;                          ///< Private folder until selection, then its file path.
        Record current;                                      ///< Owner and progress on the title thread.
        std::optional<Profile> firstSave;                    ///< Image offered for the first save, never written before confirmation.
        bool writable = false;                               ///< False before selection or if the file is unavailable.
        std::atomic<bool> failed = false;                    ///< Whether the last write failed.
        std::mutex mutex;                                    ///< Protects only the handoff to the writer.
        std::condition_variable changed;                     ///< Wakes on a new snapshot, priority change or shutdown.
        std::optional<Record> queued;                        ///< Most recent unconsumed snapshot.
        std::chrono::steady_clock::time_point deadline = {}; ///< Earliest requested flush time.
        bool stopping = false;                               ///< Drain pending work and return.
        std::thread writer;                                  ///< Joined before any storage above it is released.
    };
}
