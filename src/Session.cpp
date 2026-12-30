#include <achievements/Session.hpp>

#include <achievements/ui/AchievementScene.hpp>

#include <foundry/Mod.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/ui/screens/MenuEvents.hpp>
#include <foundry/ui/screens/MissionReportScene.hpp>
#include <foundry/ui/screens/MissionSelectScene.hpp>
#include <foundry/ui/screens/OperatorProfileScene.hpp>
#include <foundry/ui/screens/PauseMenuScene.hpp>

#include <algorithm>
#include <format>

namespace achievements
{
    using namespace foundry::ui::screens;

    Session::Session(const foundry::ModContext& context) :
        directory(context.Runner.Startup.Options.HardDisk / "bachievements"),
        texts(foundry::GetRuntime().GetTexts().Attach(context.ID, context.Directory))
    {
        if (!texts || !texts->Asset("assets/translations/menu.json"))
            return;

        auto& events = foundry::GetRuntime().GetEvents();
        subscriptions = {
            events.Subscribe<StartPromptChanged>([this](StartPromptChanged& prompt)
        {
            if (prompt.Current == StartPromptChanged::Stage::Listening)
                Reset();
        }),
            events.Subscribe<TitleMenuBuilding>([this](TitleMenuBuilding& menu)
        {
            SelectProfile(menu.Set == TitleMenuSet::NewProfile);
            AddButton(menu.Buttons, menu.Focus, false);
        }, 100),
            events.Subscribe<PauseMenuBuilding>([this](PauseMenuBuilding& menu)
        {
            AddButton(menu.Buttons, menu.Focus, true);
        }, 100),
            events.Subscribe<OperatorProfileBuilding>([this](OperatorProfileBuilding& page)
        {
            if (archive)
            {
                const auto entries = GetCatalogue();
                page.Stats.push_back({ "bachievements", MenuLabel::Text("bachievements/title"), MenuLabel::Literal(std::format("{} / {}", GetEarned(entries), entries.size())) });
            }
        }),
            events.Subscribe<MissionSelectBuilding>([this](MissionSelectBuilding&)
        {
            SelectProfile();
        }),
            events.Subscribe<MissionReportBuilding>([this](MissionReportBuilding& report)
        {
            if (archive && (report.Page == MissionReport::Results || report.Page == MissionReport::Easy))
                ObserveCampaign(true);
        }),
        };
    }

    Session::~Session()
    {
        Reset();
    }

    bool Session::IsReady() const noexcept
    {
        return std::ranges::all_of(subscriptions, [](const auto& subscription)
        {
            return static_cast<bool>(subscription);
        });
    }

    void Session::Reset()
    {
        notifications.Clear();
        returnToPause.reset();
        archive.reset();
    }

    void Session::SelectProfile(bool newOperator)
    {
        const auto* manager = black::ProfileManager::Get();
        const auto owner = progress::Profile::Read(manager);
        if (!owner)
        {
            if (archive && (archive->GetSlot() >= 0 || !manager || manager->CurrentSlot != -1))
                Reset();
            if (newOperator && !archive && manager && manager->CurrentSlot == -1)
            {
                archive.emplace(directory);
                foundry::Logger::Info("ledger: new operator, awaiting first save");
            }
            return;
        }
        if (archive && !archive->Matches(*owner) && !archive->ConfirmFirstSave(*owner))
            Reset();
        const bool continuing = archive.has_value();
        if (!continuing)
            archive.emplace(directory, *owner);
        ObserveCampaign(continuing);
        if (!continuing)
            foundry::Logger::Info("ledger: loaded slot={} earned={}", owner->Slot, GetEarned(GetCatalogue()));
    }

    void Session::ObserveCampaign(bool announce)
    {
        auto next = archive->GetLedger();
        if (const auto* profile = black::CampaignProgress::Get(); profile && next.Observe(*profile))
            Apply(next, announce);
    }

    void Session::Apply(const progress::Ledger& next, bool announce)
    {
        const auto before = archive->GetLedger().GetCatalogue();
        const auto after = next.GetCatalogue();
        const bool unlocked = GetEarned(after) > GetEarned(before);
        archive->Save(next, unlocked);
        if (!announce || !unlocked)
            return;
        for (std::size_t index = 0; index < after.size(); ++index)
        {
            if (after[index].IsEarned() && !before[index].IsEarned())
            {
                notifications.Show(after[index].Key);
                foundry::Logger::Info("ledger: unlocked {}", after[index].Key);
            }
        }
    }

    void Session::Signing(const std::byte* image)
    {
        if (const auto* manager = black::ProfileManager::Get(); archive && manager)
            archive->Signing(*manager, image);
    }

    void Session::Update()
    {
        if (!archive)
            return;
        const auto* manager = black::ProfileManager::Get();
        if (!manager)
        {
            Reset();
            return;
        }
        archive->Settle(manager->State);
        if (manager->CurrentSlot != archive->GetSlot())
        {
            const auto owner = progress::Profile::Read(manager);
            if (!owner || !archive->ConfirmFirstSave(*owner))
                Reset();
            return;
        }

        const auto* game = black::Game::Get();
        if (!game || !game->IsInMission() || game->Next || game->Paused)
            return;
        const auto* world = black::World::Get();
        if (!world || world->LoadState != 0x1C || world->Level != game->Level)
            return;
        const auto score = *black::MissionScore::Current;
        if (!score || !score->Values)
            return;
        auto next = archive->GetLedger();
        if (next.Observe(*score->Values))
            Apply(next, true);
    }

    progress::Catalogue Session::GetCatalogue() const noexcept
    {
        return archive ? archive->GetLedger().GetCatalogue() : progress::Ledger{}.GetCatalogue();
    }

    void Session::AddButton(std::vector<MenuButton>& buttons, std::size_t& focus, bool paused)
    {
        MenuButton button = { "bachievements", MenuLabel::Text("bachievements/title"), MenuCallback([this, paused](black::FrontEnd& front)
        {
            auto* const shown = foundry::GetRuntime().GetPages().Shown();
            if (!shown || !front.GetRequested().empty())
                return false;
            auto status = ui::Storage::NoProfile;
            if (archive && archive->GetSlot() >= 0)
                status = archive->CanSave() ? ui::Storage::Ready : ui::Storage::Unavailable;
            if (!shown->Follow(std::make_unique<ui::AchievementScene>(GetCatalogue(), status, front.GetPage(), paused)))
                return false;
            returnToPause = paused;
            return true;
        }) };
        const auto position = std::ranges::find(buttons, paused ? "objectives" : "operator-profile", &MenuButton::ID);
        const auto at = position != buttons.end() ? position + 1 : std::ranges::find(buttons, "quit", &MenuButton::ID);
        const auto added = buttons.insert(at, std::move(button));
        if (returnToPause == paused)
            focus = static_cast<std::size_t>(added - buttons.begin());
        returnToPause.reset();
    }
}
