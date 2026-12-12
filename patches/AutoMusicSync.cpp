#include <modules/config/config.hpp>
#include <modules/gui/gui.hpp>
#include <modules/gui/components/toggle.hpp>
#include <modules/hack/hack.hpp>

#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace eclipse::hacks::Level {
    class $hack(AutoMusicSync) {
        void init() override {
            config::setIfEmpty("level.automusicsync.threshold", 200);

            gui::MenuTab::find("tab.level")
                ->addToggle("level.automusicsync")
                ->setDescription()
                ->handleKeybinds()
                ->addOptions([](auto options) {
                    options->addInputInt("level.automusicsync.threshold", 50, 2000);
                });
        }

        [[nodiscard]] const char* getId() const override {
            return "Auto Music Sync";
        }
    };

    REGISTER_HACK(AutoMusicSync)

    class $modify(AutoMusicSyncPlayLayer, PlayLayer) {
        ADD_HOOKS_DELEGATE("level.automusicsync")

        struct Fields {
            float checkTimer = 0.f;
        };

        void postUpdate(float dt) override {
            PlayLayer::postUpdate(dt);

            auto fields = m_fields.self();
            fields->checkTimer += std::clamp(dt, 0.f, 1.f);
            if (fields->checkTimer < 0.25f)
                return;
            fields->checkTimer = 0.f;

            if (!m_level || !m_levelSettings || m_isPaused ||
                m_hasCompletedLevel || m_levelEndAnimationStarted ||
                m_gameState.m_mainSongStopped)
                return;

            if (m_isPracticeMode && !m_practiceMusicSync)
                return;

            // Song triggers have their own channel timeline. Do not seek the
            // main track while GD is managing triggered music.
            if (!m_gameState.m_songTriggerStateVectors.empty() ||
                !m_gameState.m_songChannelStates.empty())
                return;

            // Levels configured to keep their song running across resets do not
            // have a simple level-time-to-audio-time relationship.
            if (m_levelSettings->m_dontReset)
                return;

            auto* audio = FMODAudioEngine::sharedEngine();
            if (!audio || !audio->isMusicPlaying(0))
                return;

            double const expectedSeconds =
                static_cast<double>(m_levelSettings->m_songOffset) +
                m_gameState.m_levelTime;

            if (!std::isfinite(expectedSeconds) || expectedSeconds < 0.0)
                return;

            double const expectedMs = expectedSeconds * 1000.0;
            auto const targetTime = static_cast<unsigned int>(std::min(
                expectedMs,
                static_cast<double>(std::numeric_limits<unsigned int>::max())
            ));

            auto const audioTime = audio->getMusicTimeMS(0);
            auto const drift = audioTime > targetTime
                ? audioTime - targetTime
                : targetTime - audioTime;

            int const threshold = std::clamp(
                config::get<int>("level.automusicsync.threshold", 200),
                50,
                2000
            );

            if (drift > static_cast<unsigned int>(threshold))
                audio->setMusicTimeMS(targetTime, true, 0);
        }
    };
}
