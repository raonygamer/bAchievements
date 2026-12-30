#pragma once

#include <memory>
#include <string_view>

namespace achievements::ui
{
    /// Serializes unlocks in one short-lived, input-transparent scene on the title thread.
    class NotificationQueue
    {
    public:
        /// @param key Newly earned award's permanent catalogue key.
        void Show(std::string_view key);

        /// Cancels all outstanding notices when leaving this operator.
        void Clear() noexcept;

    private:
        struct Batch;
        class Banner;
        std::weak_ptr<Batch> pending; ///< Owned by the overlay, even if the scene stack clears early.
    };
}
