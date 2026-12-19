#include "InputBuffer.hpp"

#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/RingObject.hpp>

using namespace geode::prelude;

// ---- Input ----

class $modify(IBGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        bool jump = button == static_cast<int>(PlayerButton::Jump);
        if (jump && !InputBuffer::get().input(this, down, isPlayer1)) return;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processQueuedButtons(float dt, bool clearInputQueue) {
        GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
        InputBuffer::get().process(this);
    }

    int checkCollisions(PlayerObject* player, float dt, bool ignoreDamage) {
        auto& buffer = InputBuffer::get();
        buffer.record(player, { Op::Kind::Collide, dt, ignoreDamage });
        int result;
        {
            InputBuffer::Nest nest;
            result = GJBaseGameLayer::checkCollisions(player, dt, ignoreDamage);
        }
        buffer.endCollide(player);
        return result;
    }

    // ---- Keeping the ghost from touching the level ----

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt) {
        auto& buffer = InputBuffer::get();
        if (!buffer.testing() || !objects) {
            return GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);
        }
        std::vector<GameObject*> allowed;
        int size = std::min(count, static_cast<int>(objects->size()));
        for (int i = 0; i < size; i++) {
            auto object = (*objects)[i];
            if (object && buffer.allowCollision(player, object)) allowed.push_back(object);
        }
        GJBaseGameLayer::collisionCheckObjects(player, &allowed, static_cast<int>(allowed.size()), dt);
    }

    void playerTouchedRing(PlayerObject* player, RingObject* ring) {
        if (InputBuffer::get().testing() && ring) InputBuffer::get().rememberRing(ring);
        GJBaseGameLayer::playerTouchedRing(player, ring);
    }

    void flipGravity(PlayerObject* player, bool flip, bool noEffects) {
        // The layer's version can also flip the other icon in dual mode.
        if (InputBuffer::get().testing()) player->flipGravity(flip, true);
        else GJBaseGameLayer::flipGravity(player, flip, noEffects);
    }

    void gameEventTriggered(GJGameEvent event, int material, int playerID) {
        if (!InputBuffer::get().testing()) GJBaseGameLayer::gameEventTriggered(event, material, playerID);
    }
};

class $modify(IBPlayer, PlayerObject) {
    void update(float dt) {
        InputBuffer::get().beginStep(this, dt);
        InputBuffer::Nest nest;
        PlayerObject::update(dt);
    }

    void updateRotation(float dt) {
        InputBuffer::get().record(this, { Op::Kind::Rotate, dt });
        InputBuffer::Nest nest;
        PlayerObject::updateRotation(dt);
    }

    void postCollision(float dt, bool betweenSteps) {
        InputBuffer::get().record(this, { Op::Kind::PostCollide, dt, betweenSteps });
        InputBuffer::Nest nest;
        PlayerObject::postCollision(dt, betweenSteps);
    }

    void ringJump(RingObject* ring, bool skipCheck) {
        auto& buffer = InputBuffer::get();
        if (buffer.testing() && ring) buffer.rememberRing(ring);
        size_t before = m_usedRings.size();
        PlayerObject::ringJump(ring, skipCheck);
        if (m_usedRings.size() > before) buffer.clickUsed(this);
    }

    void incrementJumps() {
        InputBuffer::get().clickUsed(this);
        if (!InputBuffer::get().isGhost(this)) PlayerObject::incrementJumps();
    }

    void tryPlaceCheckpoint() {
        if (!InputBuffer::get().isGhost(this)) PlayerObject::tryPlaceCheckpoint();
    }

    void playSpiderDashEffect(CCPoint from, CCPoint to) {
        if (!InputBuffer::get().isGhost(this)) PlayerObject::playSpiderDashEffect(from, to);
    }

    void spawnCircle() {
        if (!InputBuffer::get().isGhost(this)) PlayerObject::spawnCircle();
    }
};

class $modify(IBTrigger, EffectGameObject) {
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (!InputBuffer::get().testing()) EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
};

class $modify(IBRing, RingObject) {
    void powerOnObject(int state) {
        if (!InputBuffer::get().testing()) RingObject::powerOnObject(state);
    }

    void spawnCircle() {
        if (!InputBuffer::get().testing()) RingObject::spawnCircle();
    }
};

class $modify(IBStreak, HardStreak) {
    void addPoint(CCPoint point) {
        if (!InputBuffer::get().testing()) HardStreak::addPoint(point);
    }
};

// ---- Level ----

class $modify(IBPlayLayer, PlayLayer) {
    static void onModify(auto& self) {
        // Run before noclip mods, which would otherwise hide the ghost's deaths from us
        // (and count them as yours).
        if (!self.setHookPriority("PlayLayer::destroyPlayer", Priority::First)) {
            log::warn("Could not move the death hook first, buffering may not work with noclip");
        }
    }

    void setupHasCompleted() {
        InputBuffer::get().leaveLevel();
        PlayLayer::setupHasCompleted();
        InputBuffer::get().config.refresh();
        InputBuffer::get().createGhost(this);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& buffer = InputBuffer::get();
        if (buffer.testing() || buffer.isGhost(player)) {
            buffer.ghostDied();
            return;
        }
        // In test mode the game doesn't save a new best.
        bool testMode = m_isTestMode;
        if (buffer.config.safeMode && buffer.helpedThisAttempt()) m_isTestMode = true;
        PlayLayer::destroyPlayer(player, object);
        m_isTestMode = testMode;
    }

    void levelComplete() {
        auto& buffer = InputBuffer::get();
        bool testMode = m_isTestMode;
        if (buffer.config.safeMode && buffer.helpedThisAttempt()) m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = testMode;
    }

    void resetLevel() {
        // The game has to know what you're holding when the next attempt starts.
        InputBuffer::get().flush(this);
        PlayLayer::resetLevel();
        InputBuffer::get().resetAttempt();
    }

    void postUpdate(float dt) {
        InputBuffer::get().config.refresh();
        PlayLayer::postUpdate(dt);
    }

    void onQuit() {
        InputBuffer::get().leaveLevel();
        PlayLayer::onQuit();
    }
};
