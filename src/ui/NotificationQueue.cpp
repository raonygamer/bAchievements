#include <achievements/ui/NotificationQueue.hpp>

#include <achievements/progress/Ledger.hpp>
#include <achievements/ui/Insignia.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/interface/MenuTiming.hpp>
#include <foundry/ui/MenuFont.hpp>
#include <foundry/ui/scene/CanvasScaler.hpp>
#include <foundry/ui/scene/components/Fill.hpp>
#include <foundry/ui/scene/components/Stack.hpp>
#include <foundry/ui/scene/components/Text.hpp>
#include <foundry/ui/screens/MovieStage.hpp>

#include <algorithm>
#include <array>
#include <optional>

namespace achievements::ui
{
    using namespace foundry::ui::screens;
    using namespace foundry::ui::scene;

    /// An operator can earn each entry at most once.
    struct NotificationQueue::Batch
    {
        std::array<std::string_view, std::tuple_size_v<progress::Catalogue>> Keys = {}; ///< Static catalogue strings.
        std::size_t Count = 0;                                                          ///< One past the last queued key, zero to cancel.
    };

    /// A compact service star and two lines of the game's own bitmap type.
    class NotificationQueue::Banner final : public Scene
    {
    public:
        /// @param notices Pending keys, valid independently of the operator session.
        explicit Banner(std::shared_ptr<Batch> notices) :
            queue(std::move(notices))
        {
            SetLayer(SceneLayer::Overlay);
            SetModal(false);
            SetInteractive(false);
            auto& tree = GetNodes();
            const auto root = tree.GetRoot();
            *tree.Edit<CanvasScaler>(root) = { .Reference = Stage };
            panel = tree.Create(root, "achievement");
            auto& layout = tree.EditLayout(panel);
            layout.Align.X = 0.5f;
            layout.Width = Length::Fit();
            layout.Height = Length::Fixed(48.f);
            layout.Minimum.X = 210.f;
            layout.Margin.Top = 14.f;
            layout.Padding = { 1.f, 1.f, 1.f, 1.f };
            tree.Add<Fill>(panel, Fill{ .Tint = ShadedFromARGB(0xAB839D8A) });

            const auto contents = tree.Create(panel, "contents");
            tree.EditLayout(contents).Padding = { 9.f, 0.f, 14.f, 0.f };
            tree.Add<Fill>(contents, Fill{ .Tint = ShadedFromARGB(0xEE050C08) });
            tree.Add<Stack>(contents, Stack{ .Direction = Stack::Axis::Horizontal, .Spacing = 9.f });
            const auto badge = Box(tree, contents, "star", { 30.f, 30.f });
            tree.EditLayout(badge).Align.Y = 0.5f;
            tree.Add<Insignia>(badge, Insignia{ true, Shaded });
            const auto rule = Box(tree, contents, "rule", { 1.f, 30.f });
            tree.EditLayout(rule).Align.Y = 0.5f;
            tree.Add<Fill>(rule, Fill{ .Tint = ShadedFromARGB(0xFF6F917C) });
            const auto labels = tree.Create(contents, "labels");
            tree.Add<Stack>(labels, Stack{ .Justify = 0.5f });
            caption = tree.Create(labels, "unlocked");
            tree.EditLayout(caption).Height = Length::Fixed(15.f);
            tree.Add<Text>(caption, Text{ .Size = 13.f, .Tint = ShadedFromARGB(0xFF9EB9A3), .Align = { 0.f, 0.5f }, .Capitals = true });
            name = tree.Create(labels, "name");
            tree.EditLayout(name).Height = Length::Fixed(21.f);
            tree.Add<Text>(name, Text{ .Size = 22.f, .Tint = Shaded, .Align = { 0.f, 0.5f }, .Capitals = true });
        }

    private:
        /// Advances only while the game's fonts are available. Does not consume input.
        /// @param time Capped elapsed frame time.
        void Update(const FrameTime& time, SceneInput&) override
        {
            auto& tree = GetNodes();
            if (elapsed >= Duration)
            {
                ++index;
                elapsed = 0.f;
                revision.reset();
            }
            if (index >= queue->Count)
            {
                tree.EditTransform(panel).Visible = false;
                Close();
                return;
            }
            const auto small = foundry::ui::GetMenuFont().GetAddress();
            const auto large = foundry::ui::GetBigFont().GetAddress();
            if (!small)
            {
                if (tree.GetTransform(panel).Visible)
                    tree.EditTransform(panel).Visible = false;
                return;
            }
            // The HUD uses both upper corners. The front end and pause menu put the BLACK logo
            // above their headings, so move into the left film area until play resumes.
            const auto* game = black::Game::Get();
            const bool menu = game && (game->IsInFrontEnd() || game->Paused);
            const float alignment = menu ? 0.f : 0.5f;
            if (tree.GetLayout(panel).Align.X != alignment)
            {
                auto& layout = tree.EditLayout(panel);
                layout.Align.X = alignment;
                layout.Margin.Left = menu ? layout.Margin.Top : 0.f;
            }
            const foundry::I18n& texts = foundry::GetRuntime().GetTexts();
            const auto heading = large ? large : small;
            if (revision != texts.GetRevision() || tree.GetComponent<Text>(caption)->Font.Game != small || tree.GetComponent<Text>(name)->Font.Game != heading)
            {
                revision = texts.GetRevision();
                auto* const title = tree.Edit<Text>(caption);
                title->Font = small;
                title->Value = texts.Text({}, "bachievements/unlocked");
                auto* const award = tree.Edit<Text>(name);
                award->Font = heading;
                award->Value = texts.Text({}, queue->Keys[index]);
            }
            elapsed += time.Delta;
            const float fraction = foundry::interface::MenuTiming::HasAnimations() ? std::clamp(std::min(elapsed / 0.18f, (Duration - elapsed) / 0.28f), 0.f, 1.f) : 1.f;
            const float eased = fraction * (2.f - fraction);
            if (!tree.GetTransform(panel).Visible || tree.GetTransform(panel).Opacity != eased)
            {
                auto& style = tree.EditTransform(panel);
                style.Visible = true;
                style.Opacity = eased;
                style.Translation.Y = -12.f * (1.f - eased);
            }
        }

        static constexpr float Duration = 3.4f; ///< Seconds per award, including entrance and exit.
        std::shared_ptr<Batch> queue;           ///< Only static keys, no borrowed profile objects.
        NodeID panel;                           ///< Root of the animated group.
        NodeID caption;                         ///< Localized unlock caption.
        NodeID name;                            ///< Current award.
        std::optional<std::uint64_t> revision;  ///< Translation revision used by both labels.
        std::size_t index = 0;                  ///< Next entry to present.
        float elapsed = 0.f;                    ///< Seconds this award has been visible.
    };

    void NotificationQueue::Show(std::string_view key)
    {
        auto queue = pending.lock();
        if (!queue)
        {
            queue = std::make_shared<Batch>();
            pending = queue;
            foundry::GetRuntime().GetScenes().Push<Banner>(queue);
        }
        if (queue->Count < queue->Keys.size())
            queue->Keys[queue->Count++] = key;
    }

    void NotificationQueue::Clear() noexcept
    {
        if (const auto queue = pending.lock())
            queue->Count = 0;
        pending.reset();
    }
}
