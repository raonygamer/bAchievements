#include <achievements/progress/Ledger.hpp>

#include <foundry/i18n/Catalog.hpp>
#include <runner/package/Path.hpp>
#include <runner/tests/Suite.hpp>

#include <cstdio>
#include <format>

/// Checks the zipped release artefact using the same readers that bFoundry uses at startup.
/// @return Nonzero if any menu or unlock string is missing from any supplied language.
static int Run()
{
    const auto package = runner::package::Path(BRUNNER_TEST_ARGUMENT).OpenArchive();
    if (!(package / "mod.json").IsFile() || !(package / "LICENSE").IsFile() || !(package / "lib").IsDirectory())
        return 1;
    foundry::i18n::Catalog texts;
    const auto owner = texts.Attach("bachievements", package);
    if (!owner || !texts.Asset(owner, "assets/translations/menu.json"))
        return 1;
    int failures = 0;
    const auto check = [&](std::string_view key)
    {
        if (!texts.HasKey(key))
        {
            std::fprintf(stderr, "Missing default for %.*s\n", static_cast<int>(key.size()), key.data());
            ++failures;
        }
        for (const auto* language : { "fr", "de", "it", "es" })
        {
            if (!texts.HasTranslation(language, key))
            {
                std::fprintf(stderr, "Missing %s translation for %.*s\n", language, static_cast<int>(key.size()), key.data());
                ++failures;
            }
        }
    };
    for (const auto* label : { "title", "earned", "locked", "no_profile", "no_storage", "unlocked" })
        check(std::format("bachievements/{}", label));
    for (const auto& entry : achievements::progress::Ledger{}.GetCatalogue())
    {
        check(entry.Key);
        check(std::format("{}_goal", entry.Key));
    }
    texts.Detach(owner);
    return failures ? 1 : 0;
}

/// Registers this suite with the runner test driver.
static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
