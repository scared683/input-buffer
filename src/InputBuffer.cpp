#include "InputBuffer.hpp"

#include <algorithm>
#include <utility>

using namespace geode::prelude;

namespace {
    constexpr int kJumpLimit = 240;   // longest jump worth following, in frames
    constexpr int kSettle = 20;       // must live this long after landing
    constexpr int kFlyLimit = 320;    // how far ahead to look when flying
    constexpr int kFlySoon = 180;     // later deaths are left for you to avoid
    constexpr int kFlyGain = 30;      // waiting must buy at least this much
    constexpr int kTestBudget = 6000; // most ghost frames for one input

    bool isHeld(PlayerObject* player) {
        return player->m_holdingButtons[static_cast<int>(PlayerButton::Jump)];
    }

    bool flies(PlayerObject* player) {
        return player->m_isShip || player->m_isBird || player->m_isDart || player->m_isSwing;
    }
}

void Config::refresh() {
    auto mod = Mod::get();
    enabled = mod->getSettingValue<bool>("enabled");
    bufferFrames = static_cast<int>(mod->getSettingValue<int64_t>("buffer-frames"));
    clicks = mod->getSettingValue<bool>("buffer-clicks");
    releases = mod->getSettingValue<bool>("buffer-releases");
    safeMode = mod->getSettingValue<bool>("safe-mode");
    showCounter = mod->getSettingValue<bool>("show-counter");
}

InputBuffer& InputBuffer::get() {
    static InputBuffer instance;
    return instance;
}

// ---- Watching the real player ----

InputBuffer::Track* InputBuffer::trackFor(PlayerObject* player) {
    auto layer = PlayLayer::get();
    if (!layer || !player) return nullptr;
    if (player == layer->m_player1) return &m_tracks[0];
    if (player == layer->m_player2) return &m_tracks[1];
    return nullptr;
}

void InputBuffer::beginStep(PlayerObject* player, float dt) {
    if (m_testing || m_depth > 0) return;
    auto track = this->trackFor(player);
    if (!track) return;
    if (track == &m_tracks[0]) m_now++;

    if (track->sawStep) {
        if (track->lastBottom != -1) track->resetsLogOutside = player->m_lastCollisionBottom == -1;
        track->ticksStateOutside = player->m_stateScale == track->lastScaleState - 1;
    }
    if (!track->thisStep.empty()) std::swap(track->lastStep, track->thisStep);
    track->thisStep.clear();
    track->thisStep.push_back({ Op::Kind::Update, dt });
}

void InputBuffer::record(PlayerObject* player, Op const& op) {
    if (m_testing || m_depth > 0) return;
    auto track = this->trackFor(player);
    if (track && !track->thisStep.empty()) track->thisStep.push_back(op);
}

void InputBuffer::endCollide(PlayerObject* player) {
    if (m_testing || m_depth > 0) return;
    auto track = this->trackFor(player);
    if (!track) return;
    track->lastBottom = player->m_lastCollisionBottom;
    track->lastScaleState = player->m_stateScale;
    track->sawStep = true;
}

void InputBuffer::clickUsed(PlayerObject* player) {
    if (this->isGhost(player)) m_clickUsed = true;
    else if (auto track = this->trackFor(player)) track->clickUsed = true;
}

void InputBuffer::resetAttempt() {
    m_tracks[0] = {};
    m_tracks[1] = {};
    m_queue[0].clear();
    m_queue[1].clear();
    m_helped = false;
}

// ---- The queue ----

bool InputBuffer::input(GJBaseGameLayer* layer, bool down, bool isPlayer1) {
    if (m_delivering || m_testing) return true;
    auto playLayer = PlayLayer::get();
    if (!playLayer || static_cast<GJBaseGameLayer*>(playLayer) != layer) return true;

    int slot = isPlayer1 ? 0 : 1;
    auto& queue = m_queue[slot];
    if (queue.empty() && (!config.enabled || !m_ghost || !(down ? config.clicks : config.releases))) {
        return true;
    }
    if (down && !queue.empty()) {
        // Clicking again replaces a click that is still waiting.
        if (queue.front().down) queue.clear();
        else while (!queue.empty()) this->deliver(layer, slot);
    }
    if (!down && !queue.empty() && !queue.back().down) return false;

    queue.push_back({ down, m_now, m_now });
    this->run(layer, slot);
    return false;
}

void InputBuffer::process(GJBaseGameLayer* layer) {
    if (m_delivering || m_testing) return;
    auto playLayer = PlayLayer::get();
    if (!playLayer || static_cast<GJBaseGameLayer*>(playLayer) != layer) return;
    this->run(layer, 0);
    this->run(layer, 1);
}

void InputBuffer::flush(GJBaseGameLayer* layer) {
    for (int slot : { 0, 1 }) {
        while (!m_queue[slot].empty()) this->deliver(layer, slot);
    }
}

void InputBuffer::run(GJBaseGameLayer* layer, int slot) {
    auto& queue = m_queue[slot];
    while (!queue.empty()) {
        auto& event = queue.front();
        if (m_now < event.notBefore || m_now < event.due) return;
        if (event.started < 0) event.started = m_now;

        bool wanted = config.enabled && (event.down ? config.clicks : config.releases);
        int left = event.started + config.bufferFrames - m_now;
        int wait = wanted && left > 0 ? this->decide(PlayLayer::get(), slot, event.down, left) : 0;
        if (wait > 0) {
            event.due = m_now + wait;
            m_helped = true;
            return;
        }
        this->deliver(layer, slot);
    }
}

void InputBuffer::deliver(GJBaseGameLayer* layer, int slot) {
    auto& queue = m_queue[slot];
    auto event = queue.front();
    queue.pop_front();
    if (event.started >= 0 && m_now > event.started) {
        m_stats.count++;
        m_stats.last = m_now - event.started;
        m_stats.most = std::max(m_stats.most, m_stats.last);
        m_stats.lastWasClick = event.down;
    }
    if (event.down) {
        // Keep the click as long as you held it.
        if (!queue.empty()) queue.front().notBefore = m_now + queue.front().arrived - event.arrived;
        for (auto player : this->affected(PlayLayer::get(), slot)) {
            if (auto track = this->trackFor(player)) track->clickUsed = false;
        }
    }
    m_delivering = true;
    layer->handleButton(event.down, static_cast<int>(PlayerButton::Jump), slot == 0);
    m_delivering = false;
}

std::vector<PlayerObject*> InputBuffer::affected(PlayLayer* layer, int slot) const {
    if (!layer || !layer->m_player1) return {};
    if (!layer->m_gameState.m_isDualMode || !layer->m_player2) return { layer->m_player1 };
    if (layer->m_levelSettings && layer->m_levelSettings->m_twoPlayerMode) {
        return { slot == 0 ? layer->m_player1 : layer->m_player2 };
    }
    return { layer->m_player1, layer->m_player2 };
}

// ---- Deciding ----

// How many frames to hold the input back. 0 means it goes in now, which is also the
// answer when no frame in reach works.
int InputBuffer::decide(PlayLayer* layer, int slot, bool down, int most) {
    if (!layer || !m_ghost || layer->m_levelEndAnimationStarted) return 0;
    m_budget = kTestBudget;

    std::vector<int> common;
    bool first = true;
    for (auto player : this->affected(layer, slot)) {
        auto track = this->trackFor(player);
        if (!track || track->lastStep.empty() || player->m_isDead) return 0;
        if (player->m_isLocked || player->m_controlsDisabled) return 0;
        if (isHeld(player) == down) continue;

        this->startTest(layer, player);
        auto good = this->goodFrames(layer, player, down, most);
        this->endTest(layer);
        if (first) common = std::move(good);
        else std::erase_if(common, [&](int frame) { return !std::ranges::contains(good, frame); });
        first = false;
    }
    return common.empty() ? 0 : common.front();
}

// The frames from now on which the input works, soonest first.
std::vector<int> InputBuffer::goodFrames(PlayLayer* layer, PlayerObject* player, bool down, int most) {
    bool dashing = player->m_isDashing;
    if (flies(player) && !dashing) return this->goodFramesFlying(layer, down, most);

    if (!down && !dashing) {
        // A release only matters if the click hasn't done anything yet, or for the robot.
        if (!this->trackFor(player)->clickUsed) {
            int wait = this->waitForClickUse(layer, most);
            if (wait > 0) return { wait };
        }
        if (!player->m_isRobot || player->m_isOnGround) return this->everyFrame(most);
    }

    bool dual = layer->m_gameState.m_isDualMode;
    std::vector<int> good;
    for (int frame = 0; frame <= most; frame++) {
        auto here = this->mark();
        bool works = this->landsSafely(layer, down);
        if (m_budget <= 0) break;
        this->rewind(here);
        if (works) {
            good.push_back(frame);
            if (!dual) break; // only dual needs a frame that suits both icons
        }
        if (this->step(layer) != Outcome::Alive) break;
    }
    return good;
}

std::vector<int> InputBuffer::everyFrame(int most) const {
    std::vector<int> all(most + 1);
    for (int i = 0; i <= most; i++) all[i] = i;
    return all;
}

// Cube, ball, robot and spider: the input works if you reach the ground again after it.
bool InputBuffer::landsSafely(PlayLayer* layer, bool down) {
    bool robot = m_ghost->m_isRobot;
    auto start = this->mark();

    // A robot's jump depends on how long you hold, so a short and a long one both count.
    for (int holdFor : robot && down ? std::vector{ 0, kJumpLimit } : std::vector{ 0 }) {
        this->rewind(start);
        bool flipped = m_ghost->m_isUpsideDown;
        this->hold(down);
        int sinceUse = down ? -1 : 0;
        for (int frame = 0; frame < kJumpLimit; frame++) {
            bool wasOnGround = m_ghost->m_isOnGround;
            auto outcome = this->step(layer);
            if (outcome == Outcome::Dead) break;
            if (outcome == Outcome::Unknown) return true;
            if (m_budget <= 0) return false;
            if (sinceUse < 0) {
                if (m_clickUsed || (wasOnGround && !m_ghost->m_isOnGround) ||
                    m_ghost->m_isUpsideDown != flipped) sinceUse = 0;
            }
            else sinceUse++;
            if (sinceUse == holdFor && down) this->hold(false);
            if (sinceUse >= 2 && m_ghost->m_isOnGround) {
                if (this->livesOn(layer)) return true;
                break;
            }
        }
        if (!m_died && !m_ghost->m_isOnGround) return true; // still in the air after all that
    }
    return false;
}

// After landing you can act again, so it's enough that one of your options works.
bool InputBuffer::livesOn(PlayLayer* layer) {
    auto landed = this->mark();
    for (bool click : { false, true }) {
        this->rewind(landed);
        this->hold(false);
        if (click) this->hold(true);
        bool alive = true;
        for (int frame = 0; alive && frame < kSettle; frame++) {
            auto outcome = this->step(layer);
            if (outcome == Outcome::Unknown) return true;
            alive = outcome == Outcome::Alive;
        }
        if (alive) return true;
    }
    return false;
}

// A short tap made just before landing or just before an orb: keep it held until it does
// something, but only if that gets you past something you'd otherwise hit.
int InputBuffer::waitForClickUse(PlayLayer* layer, int most) {
    auto start = this->mark();
    int used = -1;
    int length = 0;
    for (int frame = 1; frame <= kJumpLimit; frame++) {
        auto outcome = this->step(layer);
        length = frame;
        if (outcome != Outcome::Alive) break;
        if (used < 0) {
            if (m_clickUsed) {
                used = frame;
                this->hold(false);
            }
            else if (frame >= most) break;
        }
        else if (frame > used + 1 && m_ghost->m_isOnGround) break;
    }
    if (used < 0 || m_died) used = -1;

    if (used > 0) {
        this->rewind(start);
        this->hold(false);
        bool diesWithout = false;
        for (int frame = 1; frame <= length && !diesWithout; frame++) {
            auto outcome = this->step(layer);
            if (outcome == Outcome::Unknown) break;
            diesWithout = outcome == Outcome::Dead;
        }
        if (!diesWithout) used = -1;
    }
    this->rewind(start);
    return used;
}

// Ship, UFO, wave and swing never land, so look for the point where waiting suddenly
// lets you live much longer: that's the gap opening up.
std::vector<int> InputBuffer::goodFramesFlying(PlayLayer* layer, bool down, int most) {
    bool tap = down && (m_ghost->m_isBird || m_ghost->m_isSwing);
    if (!down && (m_ghost->m_isBird || m_ghost->m_isSwing)) return this->everyFrame(most);

    std::vector<int> good;
    int deathNow = 0;
    for (int frame = 0; frame <= most; frame++) {
        auto here = this->mark();
        this->hold(down);
        int lived = 0;
        while (lived < kFlyLimit) {
            auto outcome = this->step(layer);
            if (outcome == Outcome::Unknown) lived = kFlyLimit;
            if (outcome != Outcome::Alive) break;
            lived++;
            if (tap) this->hold(false);
        }
        if (m_budget <= 0) break;
        this->rewind(here);

        if (frame == 0) {
            if (lived >= kFlySoon) return this->everyFrame(most);
            deathNow = lived;
        }
        else if (frame + lived >= std::min(deathNow + 4 * frame + kFlyGain, kFlyLimit)) {
            good.push_back(frame);
            if (!layer->m_gameState.m_isDualMode) break;
        }
        if (this->step(layer) != Outcome::Alive) break;
    }
    return good;
}

// ---- The ghost ----

void InputBuffer::createGhost(PlayLayer* layer) {
    m_ghost = nullptr;
    if (!layer || !layer->m_objectLayer) return;
    auto ghost = PlayerObject::create(1, 1, layer, layer->m_objectLayer, false);
    if (!ghost) return;
    ghost->setVisible(false);
    layer->m_objectLayer->addChild(ghost);
    m_ghost = ghost;
    this->hideGhost();
}

void InputBuffer::leaveLevel() {
    this->resetAttempt();
    m_stats = {};
    m_ghost = nullptr; // the level owns it
}

void InputBuffer::hideGhost() {
    m_ghost->setVisible(false);
    for (CCNode* node : std::initializer_list<CCNode*> {
        m_ghost->m_regularTrail, m_ghost->m_shipStreak, m_ghost->m_waveTrail, m_ghost->m_ghostTrail,
        m_ghost->m_dashFireSprite, m_ghost->m_dashSpritesContainer,
        m_ghost->m_playerGroundParticles, m_ghost->m_trailingParticles,
        m_ghost->m_shipClickParticles, m_ghost->m_vehicleGroundParticles,
        m_ghost->m_ufoClickParticles, m_ghost->m_robotBurstParticles, m_ghost->m_dashParticles,
        m_ghost->m_swingBurstParticles1, m_ghost->m_swingBurstParticles2,
        m_ghost->m_landParticles0, m_ghost->m_landParticles1,
    }) {
        if (node) node->setVisible(false);
    }
}

void InputBuffer::startTest(PlayLayer* layer, PlayerObject* player) {
    PlayerState state;
    state.save(player);
    m_testing = true;
    m_testTrack = this->trackFor(player);
    m_firstStep = true;
    m_died = m_unknown = m_clickUsed = false;
    m_ghost->m_isDead = false;
    m_ghost->m_ignoreDamage = false;
    // With noclip on, the ghost still has to die, or every input would look fine.
    m_ignoredDamage = std::exchange(layer->m_ignoreDamage, false);
    m_ghost->m_playEffects = false;
    m_ghost->m_canPlaceCheckpoint = false;
    state.load(m_ghost);
    m_ghost->updatePlayerScale();
}

void InputBuffer::endTest(PlayLayer* layer) {
    layer->m_ignoreDamage = m_ignoredDamage;
    this->undoRings(0);
    this->hideGhost();
    m_testing = false;
    m_testTrack = nullptr;
}

InputBuffer::Mark InputBuffer::mark() {
    Mark mark { {}, m_rings.size(), m_firstStep };
    mark.state.save(m_ghost);
    return mark;
}

void InputBuffer::rewind(Mark const& mark) {
    this->undoRings(mark.rings);
    mark.state.load(m_ghost);
    m_firstStep = mark.firstStep;
    m_died = m_unknown = m_clickUsed = false;
}

void InputBuffer::hold(bool down) {
    if (isHeld(m_ghost) == down) return;
    if (down) m_ghost->pushButton(PlayerButton::Jump);
    else m_ghost->releaseButton(PlayerButton::Jump);
}

// Moves the ghost one frame, making the same calls the game made for the real player.
InputBuffer::Outcome InputBuffer::step(PlayLayer* layer) {
    m_budget--;
    for (auto const& op : m_testTrack->lastStep) {
        switch (op.kind) {
            case Op::Kind::Update: {
                // On the very first frame the game may have done part of this already.
                bool logDone = m_firstStep && m_ghost->m_lastCollisionBottom == -1;
                bool stateDone = m_firstStep && m_ghost->m_stateScale != m_testTrack->lastScaleState;
                if (m_testTrack->resetsLogOutside && !logDone) m_ghost->resetCollisionLog(false);
                if (m_testTrack->ticksStateOutside && !stateDone) m_ghost->updateStateVariables();
                m_firstStep = false;
                m_ghost->update(op.dt);
                break;
            }
            case Op::Kind::Rotate: m_ghost->updateRotation(op.dt); break;
            case Op::Kind::Collide: layer->checkCollisions(m_ghost, op.dt, op.flag && !m_ignoredDamage); break;
            case Op::Kind::PostCollide: m_ghost->postCollision(op.dt, op.flag); break;
        }
        if (m_died) return Outcome::Dead;
        if (m_unknown) return Outcome::Unknown;
    }
    return Outcome::Alive;
}

// ---- Keeping tests from touching the level ----

bool InputBuffer::allowCollision(PlayerObject* player, GameObject* object) {
    using Type = GameObjectType;
    switch (object->m_objectType) {
        case Type::Solid:
        case Type::Hazard:
        case Type::AnimatedHazard:
        case Type::Slope:
        case Type::YellowJumpRing:
        case Type::PinkJumpRing:
        case Type::RedJumpRing:
        case Type::GravityRing:
        case Type::GreenRing:
        case Type::DropRing:
        case Type::CustomRing:
        case Type::DashRing:
        case Type::GravityDashRing:
        case Type::SpiderOrb:
            return true;
        default: break;
    }

    bool isBarrier = false;
    switch (object->m_objectID) {
        case 1755: case 1813: case 1829: case 1859: case 2866: // D, J, S, H and F blocks
        case 2069: case 3645: // force blocks
            return true;
        case 200: case 201: case 202: case 203: case 1334: // speed portals
            isBarrier = true;
            break;
        default: break;
    }
    switch (object->m_objectType) {
        case Type::InverseGravityPortal:
        case Type::NormalGravityPortal:
        case Type::GravityTogglePortal:
        case Type::ShipPortal:
        case Type::CubePortal:
        case Type::BallPortal:
        case Type::UfoPortal:
        case Type::WavePortal:
        case Type::RobotPortal:
        case Type::SpiderPortal:
        case Type::SwingPortal:
        case Type::InverseMirrorPortal:
        case Type::NormalMirrorPortal:
        case Type::RegularSizePortal:
        case Type::MiniSizePortal:
        case Type::DualPortal:
        case Type::SoloPortal:
        case Type::TeleportPortal:
        case Type::TeleportOrb:
        case Type::YellowJumpPad:
        case Type::PinkJumpPad:
        case Type::RedJumpPad:
        case Type::GravityPad:
        case Type::SpiderPad:
        case Type::Breakable:
            isBarrier = true;
            break;
        default: break;
    }
    if (!isBarrier || m_unknown) return false;
    if (!player->getObjectRect().intersectsRect(object->getObjectRect())) return false;
    if (object->m_classType == GameObjectClassType::Effect) {
        // Already used, so it does nothing this time.
        if (static_cast<EffectGameObject*>(object)->hasBeenActivatedByPlayer(player)) return false;
    }
    m_unknown = true;
    return false;
}

void InputBuffer::rememberRing(RingObject* ring) {
    m_rings.push_back({
        ring, ring->m_activated, ring->m_activatedByPlayer1, ring->m_activatedByPlayer2,
        ring->m_isActivated, ring->m_isRingPoweredOn, ring->m_poweredOn, ring->m_claimTouch
    });
}

void InputBuffer::undoRings(size_t mark) {
    while (m_rings.size() > mark) {
        auto const& saved = m_rings.back();
        saved.ring->m_activated = saved.activated;
        saved.ring->m_activatedByPlayer1 = saved.activated1;
        saved.ring->m_activatedByPlayer2 = saved.activated2;
        saved.ring->m_isActivated = saved.isActivated;
        saved.ring->m_isRingPoweredOn = saved.ringPowered;
        saved.ring->m_poweredOn = saved.powered;
        saved.ring->m_claimTouch = saved.claimTouch;
        m_rings.pop_back();
    }
}
