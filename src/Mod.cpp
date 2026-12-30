#include <achievements/Session.hpp>

#include <foundry/Mod.hpp>
#include <foundry/Runtime.hpp>
#include <foundry/black/Game.hpp>

namespace achievements
{
    /// Library-local loader callbacks.
    namespace
    {
        /// Valid from successful startup through the end of title execution.
        std::unique_ptr<Session> Active;

        /// @param context Loader-owned services.
        /// @return False for an incompatible host, missing game symbols or an unavailable runtime feature.
        bool Start(foundry::ModContext& context)
        {
            if (context.Runner.Version != runner::Context::CurrentVersion || !context.Runner.Machine || Active)
                return false;
            foundry::Mod::Initialize(context);
            if (!black::ProfileManager::Current || !black::ProfileManager::Sign || !black::CampaignProgress::Live ||
                !black::Game::Current || !black::World::Current || !black::MissionScore::Current)
            {
                foundry::Logger::Warn("startup: required BLACK profile or score symbols unavailable");
                return false;
            }
            try
            {
                auto session = std::make_unique<Session>(context);
                if (!session->IsReady())
                {
                    foundry::Logger::Warn("startup: menu registrations or translations unavailable");
                    return false;
                }
                context.Hooks.HookFunction(black::ProfileManager::Sign, [](auto& original, foundry::GPointer<std::byte> image)
                {
                    original(image);
                    if (Active)
                        Active->Signing(image.Get());
                });
                if (!foundry::GetRuntime().GetFrameEnd().Add("achievement progress", []
                {
                    if (Active)
                        Active->Update();
                }))
                    return false;
                Active = std::move(session);
                return true;
            }
            catch (const std::exception& error)
            {
                foundry::Logger::Error("startup: {}", error.what());
                return false;
            }
        }

        /// Unsubscribes and flushes the final ledger before bFoundry removes our hook.
        void Stop()
        {
            Active.reset();
        }
    }
}

/// @param version Runtime ABI requested by the loader.
/// @return This library's callbacks, or null for an incompatible loader.
FOUNDRY_EXPORT const foundry::ModModule* FoundryQueryMod(std::uint32_t version)
{
    static constexpr foundry::ModModule Module = { foundry::ModABIVersion, sizeof(foundry::ModModule), &achievements::Start, &achievements::Stop, FOUNDRY_MOD_NAMESPACE };
    return version == Module.Version ? &Module : nullptr;
}
