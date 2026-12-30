#include <achievements/ui/AchievementScene.hpp>
#include <achievements/ui/Insignia.hpp>

#include <foundry/Runtime.hpp>
#include <foundry/ui/scene/components/Fill.hpp>
#include <foundry/ui/scene/components/Stack.hpp>
#include <foundry/ui/scene/components/Text.hpp>
#include <foundry/ui/screens/OptionsMenuScene.hpp>

#include <format>

namespace achievements::ui
{
    using namespace foundry::ui::screens;
    using namespace foundry::ui::scene;

    MenuPageDesign AchievementScene::Design(const progress::Catalogue& entries, bool paused)
    {
        using foundry::ui::options::OptionMenus;
        auto design = OptionsMenuScene::Design(paused ? OptionMenus::Pause : OptionMenus::Title, MenuLabel::Text("bachievements/title"));
        design.Logo = true;
        design.TitleField = { ValueWidth, HeadingPitch };
        design.Values = true;
        if (paused)
            design.TextAnim = MenuTextAnim::None;
        design.Prompts = {
            { ButtonPromptBlueprint::Select({}), MenuLabel::GameString("$FE_SELECT") },
            { ButtonPromptBlueprint::Back({}), MenuLabel::GameString("$FE_BACK") },
        };
        for (const auto& entry : entries)
            design.Rows.push_back(MenuLabel::Text(std::string(entry.Key)));
        return design;
    }

    AchievementScene::AchievementScene(const progress::Catalogue& entries, Storage status, std::string_view parent, bool paused) :
        MenuPageScene(Design(entries, paused)),
        catalogue(entries),
        returnPage(parent)
    {
        auto& tree = GetNodes();
        const auto header = AddSection(Section::AboveRows);
        tree.EditLayout(header).Width = Length::Fixed(ValueWidth);
        const auto pair = tree.Create(header, "summary");
        tree.EditLayout(pair).Height = Length::Fit();
        const auto earned = GetEarned(entries);
        AddCaption(pair, MenuLabel::Text("bachievements/earned"), RowTint);
        const auto count = AddCaption(pair, MenuLabel::Literal(std::format("{} / {}", earned, entries.size())));
        tree.EditLayout(count).Align.X = 1.f;

        const auto meter = tree.Create(header, "meter");
        tree.EditLayout(meter).Height = Length::Fixed(4.f);
        tree.EditLayout(meter).Margin = { 0.f, SectionGap, 0.f, SectionGap };
        tree.Add<Stack>(meter, Stack{ .Direction = Stack::Axis::Horizontal, .Spacing = 2.f });
        for (std::size_t index = 0; index < entries.size(); ++index)
        {
            const auto tick = tree.Create(meter, "tick");
            tree.Add<Fill>(tick, Fill{ .Tint = index < earned ? Shaded : ShadedFromARGB(0xFF405549) });
            constexpr float PrefixWidth = 21.f;
            const auto prefix = AddRowPrefix(index, PrefixWidth);
            const auto star = Box(tree, prefix, "star", { 14.f, 14.f });
            tree.EditLayout(star).Align.Y = 0.5f;
            const bool awarded = entries[index].IsEarned();
            tree.Add<Insignia>(star, Insignia{ awarded, awarded ? Shaded : RowTint });
        }
        if (status != Storage::Ready)
        {
            const auto label = status == Storage::NoProfile ? "bachievements/no_profile" : "bachievements/no_storage";
            const auto warning = AddCaption(header, MenuLabel::Text(label), Shaded, ValueWidth);
            tree.EditLayout(warning).Margin.Bottom = SectionGap;
        }

        const auto detail = AddSection(Section::BelowRows);
        tree.EditLayout(detail).Width = Length::Fixed(ValueWidth);
        const auto line = tree.Create(detail, "rule");
        tree.EditLayout(line).Height = Length::Fixed(1.f);
        tree.EditLayout(line).Margin = { 0.f, SectionGap, 0.f, SectionGap };
        tree.Add<Fill>(line, Fill{ .Tint = RowTint });
        requirement = AddCaption(detail, MenuLabel::Literal({}), Shaded, ValueWidth);
        tree.EditLayout(requirement).Minimum.Y = 3.f * tree.GetComponent<Text>(requirement)->Size;
        Refresh();
    }

    void AchievementScene::Refresh()
    {
        const foundry::I18n& texts = foundry::GetRuntime().GetTexts();
        if (revision != texts.GetRevision())
        {
            revision = texts.GetRevision();
            shown.reset();
            const auto earned = texts.Text({}, "bachievements/earned");
            const auto locked = texts.Text({}, "bachievements/locked");
            for (std::size_t index = 0; index < catalogue.size(); ++index)
            {
                const auto& entry = catalogue[index];
                if (entry.IsEarned())
                    SetValue(index, earned, true);
                else if (entry.Target == 1)
                    SetValue(index, locked, true);
                else
                    SetValue(index, std::format("{} / {}", entry.Progress, entry.Target), true);
            }
        }
        const auto selected = GetFocus();
        if (selected < catalogue.size() && shown != selected)
        {
            shown = selected;
            GetNodes().Edit<Text>(requirement)->Value = texts.Text({}, std::format("{}_goal", catalogue[selected].Key));
        }
    }

    void AchievementScene::FrontEndUpdate(black::FrontEnd& frontEnd)
    {
        MenuPageScene::FrontEndUpdate(frontEnd);
        Refresh();
    }

    bool AchievementScene::Confirm(black::FrontEnd& frontEnd, std::size_t)
    {
        return GoBack(frontEnd);
    }

    bool AchievementScene::GoBack(black::FrontEnd& frontEnd)
    {
        return frontEnd.Open(returnPage);
    }
}
