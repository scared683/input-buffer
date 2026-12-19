#pragma once

#include "PlayerSnapshot.hpp"

#include <deque>
#include <unordered_set>
#include <vector>

struct Config {
    bool enabled = true;
    int bufferFrames = 30;
    bool forceClicks = true;
    bool forceReleases = true;
    bool safeMode = true;

    void refresh();
};

// One call the game made on the player during a physics step.
struct Op {
    enum class Kind { Update, Rotate, Collide, PostCollide, Push, Release };
    Kind kind;
    float dt = 0.f;
    bool flag = false;
    PlayerButton button = PlayerButton::Jump;

    bool isInput() const { return kind == Kind::Push || kind == Kind::Release; }
};

// The player right before a step, and what the game then did in it.
struct Step {
    PlayerSnapshot before;
    bool held = false;
    std::vector<Op> ops;
};

struct Track {
    std::deque<Step> history;

    bool physicallyHeld = false; // what your finger is doing
    bool overriding = false;     // the game is being told something else
    int overrideLeft = 0;        // frames until the game goes back to your finger

    // Set when something happened that a rewind must not cross (portal, pad, orb).
    bool barrier = false;
    std::unordered_set<int> usedRings;

    // Learned while playing: work the game does between the calls we can see.
    int lastBottom = -1;
    int lastScaleState = 0;
    bool sawStep = false;
    bool resetsLogOutside = true;
    bool ticksStateOutside = false;

    void reset() { *this = Track(); }
};

class Rescuer {
public:
    static Rescuer& get();

    Config config;

    // Player calls, as made by the game. `input` returns false to swallow the input.
    bool input(PlayerObject* player, PlayerButton button, bool push);
    void beforeUpdate(PlayerObject* player, float dt);
    void record(PlayerObject* player, Op const& op);
    void beginCollide(PlayerObject* player, float dt, bool ignoreDamage);
    void endCollide(PlayLayer* layer, PlayerObject* player);

    // Returns true if the death should not happen (yet).
    bool interceptDeath(PlayerObject* player, GameObject* object);
    void barrier(PlayerObject* player);
    void resetAttempt(PlayLayer* layer);

    // Nested calls are part of the outer one and are not recorded.
    struct Nest {
        Nest() { Rescuer::get().m_depth++; }
        ~Nest() { Rescuer::get().m_depth--; }
    };

    bool replaying() const { return m_mode != Mode::Live; }
    bool simulating() const { return m_mode == Mode::Simulating; }
    bool savedThisAttempt() const { return m_savedThisAttempt; }

    // Only while simulating.
    bool allowCollision(PlayerObject* player, GameObject* object);
    void rememberRing(RingObject* ring);

private:
    enum class Mode { Live, Simulating, Committing };

    struct RingState {
        RingObject* ring;
        bool activated, activated1, activated2, isActivated, ringPowered, powered, claimTouch;
    };
    struct Attempt {
        size_t index = 0;
        bool target = false;
        int score = -1;
    };

    Track* trackFor(PlayerObject* player);
    bool rescue(PlayLayer* layer, PlayerObject* player, Track& track);
    int simulate(PlayLayer* layer, PlayerObject* player, Track const& track, size_t index, bool target);
    int lookAhead(PlayLayer* layer, PlayerObject* player, Track const& track);
    bool replayPast(PlayLayer* layer, PlayerObject* player, Track const& track, size_t index, bool target);
    void play(PlayLayer* layer, PlayerObject* player, Track const& track, Op const& op, bool firstOfReplay);
    void betweenSteps(PlayerObject* player, Track const& track);
    void rewriteHistory(PlayLayer* layer, PlayerObject* player, Track& track, Attempt const& done);
    void setHeld(PlayerObject* player, bool held);
    void undoRings(size_t mark);

    Track m_tracks[2];
    Mode m_mode = Mode::Live;
    int m_depth = 0;

    PlayerObject* m_colliding = nullptr;
    bool m_deathPending = false;
    GameObject* m_killer = nullptr;
    bool m_letDie = false;
    bool m_savedThisAttempt = false;

    PlayerObject* m_simPlayer = nullptr;
    bool m_simDied = false;
    bool m_simHitBarrier = false;
    std::vector<RingState> m_rings;
};
