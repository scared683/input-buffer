#include "Rescuer.hpp"

using namespace geode::prelude;

namespace {
    // A save only counts if the icon then stays alive for a moment.
    constexpr int kLookAhead = 40;
    constexpr int kMinLookAhead = 6;
    // Longest the game is kept on the forced input while waiting for yours.
    constexpr int kMaxOverride = 60;

    bool isHeld(PlayerObject* player) {
        return player->m_holdingButtons[static_cast<int>(PlayerButton::Jump)];
    }

    bool usedNewRing(PlayerObject* player, Track const& track) {
        for (int id : player->m_usedRings) {
            if (!track.usedRings.contains(id)) return true;
        }
        return false;
    }
}

void Config::refresh() {
    auto mod = Mod::get();
    enabled = mod->getSettingValue<bool>("enabled");
    bufferFrames = static_cast<int>(mod->getSettingValue<int64_t>("buffer-frames"));
    forceClicks = mod->getSettingValue<bool>("force-clicks");
    forceReleases = mod->getSettingValue<bool>("force-releases");
    safeMode = mod->getSettingValue<bool>("safe-mode");
}

Rescuer& Rescuer::get() {
    static Rescuer instance;
    return instance;
}

Track* Rescuer::trackFor(PlayerObject* player) {
    auto layer = PlayLayer::get();
    if (!layer || !player) return nullptr;
    if (player == layer->m_player1) return &m_tracks[0];
    if (player == layer->m_player2) return &m_tracks[1];
    return nullptr;
}

void Rescuer::resetAttempt(PlayLayer* layer) {
    m_savedThisAttempt = false;
    m_tracks[0].reset();
    m_tracks[1].reset();
    if (layer && layer->m_player1) m_tracks[0].physicallyHeld = isHeld(layer->m_player1);
    if (layer && layer->m_player2) m_tracks[1].physicallyHeld = isHeld(layer->m_player2);
}

// ---- Watching the game ----

bool Rescuer::input(PlayerObject* player, PlayerButton button, bool push) {
    if (replaying() || m_depth > 0) return true;
    auto track = this->trackFor(player);
    if (!track) return true;

    if (button == PlayerButton::Jump) {
        track->physicallyHeld = push;
        if (track->overriding) {
            track->overriding = false;
            // This is the late input we already put in, so it must not count twice.
            if (isHeld(player) == push) return false;
        }
    }
    this->record(player, { push ? Op::Kind::Push : Op::Kind::Release, 0.f, false, button });
    return true;
}

void Rescuer::record(PlayerObject* player, Op const& op) {
    if (replaying() || m_depth > 0) return;
    auto track = this->trackFor(player);
    if (track && !track->history.empty()) track->history.back().ops.push_back(op);
}

void Rescuer::beforeUpdate(PlayerObject* player, float dt) {
    if (replaying() || m_depth > 0) return;
    auto track = this->trackFor(player);
    if (!track) return;

    if (track->sawStep) {
        if (track->lastBottom != -1) {
            track->resetsLogOutside = player->m_lastCollisionBottom == -1;
        }
        track->ticksStateOutside = player->m_stateScale == track->lastScaleState - 1;
    }

    if (track->overriding && --track->overrideLeft <= 0) {
        track->overriding = false;
        bool held = isHeld(player);
        // Letting go is always safe to hand back. Pressing again is only the same thing
        // as "still holding" for the ship and wave; elsewhere it would be a second click.
        bool continuous = player->m_isShip || player->m_isDart;
        if (held != track->physicallyHeld && (held || continuous)) {
            this->setHeld(player, track->physicallyHeld);
        }
    }

    if (!config.enabled) {
        track->history.clear();
        return;
    }
    size_t limit = static_cast<size_t>(std::max(config.bufferFrames, 1));
    while (track->history.size() > limit) track->history.pop_front();

    // Reuse the oldest step's memory instead of allocating one each time.
    Step step;
    if (track->history.size() == limit) {
        step = std::move(track->history.front());
        track->history.pop_front();
        step.ops.clear();
    }
    step.before.save(player);
    step.held = isHeld(player);
    step.ops.push_back({ Op::Kind::Update, dt });
    track->history.push_back(std::move(step));
}

void Rescuer::beginCollide(PlayerObject* player, float dt, bool ignoreDamage) {
    if (replaying() || m_depth > 0 || !this->trackFor(player)) return;
    this->record(player, { Op::Kind::Collide, dt, ignoreDamage });
    m_colliding = player;
    m_deathPending = false;
    m_killer = nullptr;
}

void Rescuer::endCollide(PlayLayer* layer, PlayerObject* player) {
    if (replaying() || m_depth > 0 || m_colliding != player) return;
    m_colliding = nullptr;
    auto track = this->trackFor(player);
    if (!track) return;

    // Orbs give a rewind something it can't undo, the same as portals and pads.
    if (usedNewRing(player, *track) || player->m_wasTeleported) track->barrier = true;

    if (m_deathPending) {
        m_deathPending = false;
        if (!track->barrier && this->rescue(layer, player, *track)) {
            m_savedThisAttempt = true;
        }
        else {
            track->history.clear();
            m_letDie = true;
            layer->destroyPlayer(player, m_killer);
            m_letDie = false;
        }
        m_killer = nullptr;
    }
    if (track->barrier) {
        track->barrier = false;
        track->history.clear();
    }
    track->usedRings = player->m_usedRings;
    track->lastBottom = player->m_lastCollisionBottom;
    track->lastScaleState = player->m_stateScale;
    track->sawStep = true;
}

void Rescuer::barrier(PlayerObject* player) {
    if (replaying() || m_colliding != player) return;
    if (auto track = this->trackFor(player)) track->barrier = true;
}

bool Rescuer::interceptDeath(PlayerObject* player, GameObject* object) {
    if (replaying()) {
        if (player == m_simPlayer) m_simDied = true;
        return true;
    }
    auto layer = PlayLayer::get();
    if (m_letDie || !config.enabled || !layer) return false;
    if (!player || player != m_colliding) return false;
    // The game "kills" the player on this spike itself, to check for cheats.
    if (object && object == layer->m_anticheatSpike) return false;
    if (player->m_isDead || player->m_isLocked || player->m_controlsDisabled) return false;
    if (layer->m_levelEndAnimationStarted) return false;

    // Let the collision check finish first, then decide in endCollide.
    if (!m_deathPending) {
        m_deathPending = true;
        m_killer = object;
    }
    return true;
}

// ---- Going back and trying again ----

void Rescuer::setHeld(PlayerObject* player, bool held) {
    if (isHeld(player) == held) return;
    Nest nest; // our own input, not yours
    if (held) player->pushButton(PlayerButton::Jump);
    else player->releaseButton(PlayerButton::Jump);
}

void Rescuer::betweenSteps(PlayerObject* player, Track const& track) {
    if (track.resetsLogOutside) player->resetCollisionLog(false);
    if (track.ticksStateOutside) player->updateStateVariables();
}

void Rescuer::play(PlayLayer* layer, PlayerObject* player, Track const& track, Op const& op, bool firstOfReplay) {
    switch (op.kind) {
        case Op::Kind::Update:
            if (!firstOfReplay) this->betweenSteps(player, track);
            player->update(op.dt);
            break;
        case Op::Kind::Rotate: player->updateRotation(op.dt); break;
        case Op::Kind::Collide: layer->checkCollisions(player, op.dt, op.flag); break;
        case Op::Kind::PostCollide: player->postCollision(op.dt, op.flag); break;
        case Op::Kind::Push: player->pushButton(op.button); break;
        case Op::Kind::Release: player->releaseButton(op.button); break;
    }
}

// Replays from a past step up to now, with the jump button on `target` all the way.
bool Rescuer::replayPast(PlayLayer* layer, PlayerObject* player, Track const& track, size_t index, bool target) {
    track.history[index].before.load(player);
    m_simDied = m_simHitBarrier = false;
    this->setHeld(player, target);
    bool first = true;
    for (size_t i = index; i < track.history.size(); i++) {
        for (auto const& op : track.history[i].ops) {
            if (op.isInput() && op.button == PlayerButton::Jump) continue;
            this->play(layer, player, track, op, first);
            first = false;
            if (m_simDied || m_simHitBarrier) return false;
        }
    }
    return true;
}

// Makes the history match what now "happened", so a later save can still go back
// past this one (a ship, for example, may need its release moved even earlier).
void Rescuer::rewriteHistory(PlayLayer* layer, PlayerObject* player, Track& track, Attempt const& done) {
    // An orb used on the way can't be unused, so nothing before it may be replayed.
    if (usedNewRing(player, track)) {
        track.history.clear();
        return;
    }
    PlayerSnapshot now;
    now.save(player);
    m_mode = Mode::Simulating;
    track.history[done.index].before.load(player);
    m_simDied = m_simHitBarrier = false;
    this->setHeld(player, done.target);
    for (size_t i = done.index; i < track.history.size(); i++) {
        auto& step = track.history[i];
        std::erase_if(step.ops, [](Op const& op) {
            return op.isInput() && op.button == PlayerButton::Jump;
        });
        bool first = true;
        for (auto const& op : step.ops) {
            if (first) {
                if (i != done.index) this->betweenSteps(player, track);
                step.before.save(player);
                step.held = done.target;
            }
            first = false;
            this->play(layer, player, track, op, true);
        }
    }
    this->undoRings(0);
    now.load(player);
}

// How many more frames the player lives if nothing else is pressed.
int Rescuer::lookAhead(PlayLayer* layer, PlayerObject* player, Track const& track) {
    // The current step is only partly done, so copy the shape of the one before it.
    auto const& steps = track.history;
    auto const& pattern = steps[steps.size() > 1 ? steps.size() - 2 : 0].ops;
    size_t rest = 0;
    for (size_t i = 0; i < pattern.size(); i++) {
        if (pattern[i].kind == Op::Kind::Collide) rest = i + 1;
    }
    for (int frame = 0; frame <= kLookAhead; frame++) {
        for (size_t i = frame == 0 ? rest : 0; i < pattern.size(); i++) {
            if (pattern[i].isInput()) continue;
            this->play(layer, player, track, pattern[i], false);
            if (m_simDied) return frame;
            // Past a portal or pad we can't predict, and the game takes over anyway.
            if (m_simHitBarrier) return kLookAhead;
        }
    }
    return kLookAhead;
}

int Rescuer::simulate(PlayLayer* layer, PlayerObject* player, Track const& track, size_t index, bool target) {
    int score = -1;
    if (this->replayPast(layer, player, track, index, target)) {
        PlayerSnapshot now;
        now.save(player);
        size_t mark = m_rings.size();
        score = this->lookAhead(layer, player, track);
        if (score < kLookAhead) {
            // You can still react after the save, so also try the other input.
            this->undoRings(mark);
            now.load(player);
            m_simDied = m_simHitBarrier = false;
            this->setHeld(player, !target);
            score = std::max(score, this->lookAhead(layer, player, track));
        }
    }
    this->undoRings(0);
    return score;
}

bool Rescuer::rescue(PlayLayer* layer, PlayerObject* player, Track& track) {
    if (track.history.empty()) return false;

    auto other = player == layer->m_player1 ? layer->m_player2 : layer->m_player1;
    bool dual = layer->m_gameState.m_isDualMode && other;
    PlayerSnapshot here, otherHere;
    here.save(player);
    if (dual) otherHere.save(other);

    m_mode = Mode::Simulating;
    m_simPlayer = player;

    // Newest first, so your input is moved by as few frames as possible.
    Attempt best;
    for (size_t index = track.history.size(); index-- > 0;) {
        bool target = !track.history[index].held;
        if (target ? !config.forceClicks : !config.forceReleases) continue;
        int score = this->simulate(layer, player, track, index, target);
        if (dual) otherHere.load(other);
        if (score > best.score) best = { index, target, score };
        if (score >= kLookAhead) break;
    }

    bool saved = false;
    if (best.score >= kMinLookAhead) {
        // Same replay once more, now for real: orbs, triggers and effects go off.
        m_mode = Mode::Committing;
        saved = this->replayPast(layer, player, track, best.index, best.target);
        if (saved) {
            if (dual) otherHere.save(other);
            this->rewriteHistory(layer, player, track, best);
            if (dual) otherHere.load(other);
        }
    }
    m_mode = Mode::Live;
    m_simPlayer = nullptr;

    if (!saved) {
        here.load(player);
        if (dual) otherHere.load(other);
        return false;
    }

    log::debug(
        "Forced a {} {} frames back", best.target ? "click" : "release",
        track.history.size() - best.index
    );
    track.overriding = best.target != track.physicallyHeld;
    track.overrideLeft = std::min(config.bufferFrames, kMaxOverride);
    return true;
}

// ---- Keeping simulations from touching the level ----

bool Rescuer::allowCollision(PlayerObject* player, GameObject* object) {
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
    if (!isBarrier || m_simHitBarrier) return false;
    if (!player->getObjectRect().intersectsRect(object->getObjectRect())) return false;
    if (object->m_classType == GameObjectClassType::Effect) {
        // Already used, so it does nothing this time.
        if (static_cast<EffectGameObject*>(object)->hasBeenActivatedByPlayer(player)) return false;
    }
    m_simHitBarrier = true;
    return false;
}

void Rescuer::rememberRing(RingObject* ring) {
    m_rings.push_back({
        ring, ring->m_activated, ring->m_activatedByPlayer1, ring->m_activatedByPlayer2,
        ring->m_isActivated, ring->m_isRingPoweredOn, ring->m_poweredOn, ring->m_claimTouch
    });
}

void Rescuer::undoRings(size_t mark) {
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
