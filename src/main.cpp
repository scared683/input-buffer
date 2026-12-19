#include "Rescuer.hpp"

#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/RingObject.hpp>

using namespace geode::prelude;

class $modify(IBPlayer, PlayerObject) {
    bool pushButton(PlayerButton button) {
        if (!Rescuer::get().input(this, button, true)) return true;
        return PlayerObject::pushButton(button);
    }

    bool releaseButton(PlayerButton button) {
        if (!Rescuer::get().input(this, button, false)) return true;
        return PlayerObject::releaseButton(button);
    }

    void update(float dt) {
        Rescuer::get().beforeUpdate(this, dt);
        Rescuer::Nest nest;
        PlayerObject::update(dt);
    }

    void updateRotation(float dt) {
        Rescuer::get().record(this, { Op::Kind::Rotate, dt });
        Rescuer::Nest nest;
        PlayerObject::updateRotation(dt);
    }

    void postCollision(float dt, bool betweenSteps) {
        Rescuer::get().record(this, { Op::Kind::PostCollide, dt, betweenSteps });
        Rescuer::Nest nest;
        PlayerObject::postCollision(dt, betweenSteps);
    }

    void ringJump(RingObject* ring, bool skipCheck) {
        if (Rescuer::get().simulating() && ring) Rescuer::get().rememberRing(ring);
        PlayerObject::ringJump(ring, skipCheck);
    }

    void incrementJumps() {
        if (!Rescuer::get().simulating()) PlayerObject::incrementJumps();
    }

    void tryPlaceCheckpoint() {
        if (!Rescuer::get().replaying()) PlayerObject::tryPlaceCheckpoint();
    }

    void playSpiderDashEffect(CCPoint from, CCPoint to) {
        if (!Rescuer::get().simulating()) PlayerObject::playSpiderDashEffect(from, to);
    }
};

class $modify(IBGameLayer, GJBaseGameLayer) {
    int checkCollisions(PlayerObject* player, float dt, bool ignoreDamage) {
        auto& rescuer = Rescuer::get();
        rescuer.beginCollide(player, dt, ignoreDamage);
        int result;
        {
            Rescuer::Nest nest;
            result = GJBaseGameLayer::checkCollisions(player, dt, ignoreDamage);
        }
        auto layer = PlayLayer::get();
        if (layer && static_cast<GJBaseGameLayer*>(layer) == this) rescuer.endCollide(layer, player);
        return result;
    }

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt) {
        auto& rescuer = Rescuer::get();
        if (!rescuer.simulating() || !objects) {
            return GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);
        }
        std::vector<GameObject*> allowed;
        int size = std::min(count, static_cast<int>(objects->size()));
        for (int i = 0; i < size; i++) {
            auto object = (*objects)[i];
            if (object && rescuer.allowCollision(player, object)) allowed.push_back(object);
        }
        GJBaseGameLayer::collisionCheckObjects(player, &allowed, static_cast<int>(allowed.size()), dt);
    }

    void playerTouchedRing(PlayerObject* player, RingObject* ring) {
        if (Rescuer::get().simulating() && ring) Rescuer::get().rememberRing(ring);
        GJBaseGameLayer::playerTouchedRing(player, ring);
    }

    void bumpPlayer(PlayerObject* player, EffectGameObject* object) {
        Rescuer::get().barrier(player);
        GJBaseGameLayer::bumpPlayer(player, object);
    }

    void flipGravity(PlayerObject* player, bool flip, bool noEffects) {
        Rescuer::get().barrier(player);
        GJBaseGameLayer::flipGravity(player, flip, noEffects);
    }

    void playerWillSwitchMode(PlayerObject* player, GameObject* object) {
        Rescuer::get().barrier(player);
        GJBaseGameLayer::playerWillSwitchMode(player, object);
    }

    void teleportPlayer(TeleportPortalObject* object, PlayerObject* player) {
        Rescuer::get().barrier(player);
        GJBaseGameLayer::teleportPlayer(object, player);
    }

    void toggleDualMode(GameObject* object, bool dual, PlayerObject* player, bool noEffects) {
        Rescuer::get().barrier(player);
        GJBaseGameLayer::toggleDualMode(object, dual, player, noEffects);
    }

    void gameEventTriggered(GJGameEvent event, int material, int playerID) {
        if (!Rescuer::get().simulating()) GJBaseGameLayer::gameEventTriggered(event, material, playerID);
    }
};

// Size, speed and direction changes go through the player directly.
class $modify(IBPlayerState, PlayerObject) {
    void togglePlayerScale(bool enable, bool noEffects) {
        Rescuer::get().barrier(this);
        PlayerObject::togglePlayerScale(enable, noEffects);
    }

    void updateTimeMod(float speed, bool noEffects) {
        Rescuer::get().barrier(this);
        PlayerObject::updateTimeMod(speed, noEffects);
    }

    void doReversePlayer(bool reverse) {
        Rescuer::get().barrier(this);
        PlayerObject::doReversePlayer(reverse);
    }
};

class $modify(IBPlayLayer, PlayLayer) {
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& rescuer = Rescuer::get();
        if (rescuer.interceptDeath(player, object)) return;

        // In test mode the game doesn't save a new best.
        bool testMode = m_isTestMode;
        if (rescuer.config.safeMode && rescuer.savedThisAttempt()) m_isTestMode = true;
        PlayLayer::destroyPlayer(player, object);
        m_isTestMode = testMode;
    }

    void levelComplete() {
        auto& rescuer = Rescuer::get();
        bool testMode = m_isTestMode;
        if (rescuer.config.safeMode && rescuer.savedThisAttempt()) m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = testMode;
    }

    void resetLevel() {
        Rescuer::get().config.refresh();
        PlayLayer::resetLevel();
        Rescuer::get().resetAttempt(this);
    }

    void postUpdate(float dt) {
        Rescuer::get().config.refresh();
        PlayLayer::postUpdate(dt);
    }

    void onQuit() {
        Rescuer::get().resetAttempt(nullptr);
        PlayLayer::onQuit();
    }
};

// Nothing a simulation does may be seen or set off anything in the level.
class $modify(IBTrigger, EffectGameObject) {
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (!Rescuer::get().simulating()) EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
};

class $modify(IBRing, RingObject) {
    void powerOnObject(int state) {
        if (!Rescuer::get().simulating()) RingObject::powerOnObject(state);
    }

    void spawnCircle() {
        if (!Rescuer::get().simulating()) RingObject::spawnCircle();
    }
};

class $modify(IBStreak, HardStreak) {
    void addPoint(CCPoint point) {
        if (!Rescuer::get().simulating()) HardStreak::addPoint(point);
    }
};
