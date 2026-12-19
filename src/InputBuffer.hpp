#pragma once

#include "PlayerState.hpp"

#include <deque>
#include <unordered_set>

struct Config {
    bool enabled = true;
    int bufferFrames = 30;
    bool clicks = true;
    bool releases = true;
    bool safeMode = true;
    bool showCounter = true;

    void refresh();
};

// One call the game makes on the player during a physics step.
struct Op {
    enum class Kind { Update, Rotate, Collide, PostCollide };
    Kind kind;
    float dt = 0.f;
    bool flag = false;
};

// What the mod has done since you opened the level, for the on-screen counter.
struct Stats {
    int count = 0;
    int last = 0; // frames
    int most = 0;
    bool lastWasClick = true;
};

// Holds back clicks and releases that came too early, until the first frame on which
// they get you through. The real player is never moved or changed: trying things out
// happens on a hidden copy ("the ghost").
class InputBuffer {
public:
    static InputBuffer& get();

    Config config;

    // Returns true if the game should act on the input now.
    bool input(GJBaseGameLayer* layer, bool down, bool isPlayer1);
    void process(GJBaseGameLayer* layer);
    void flush(GJBaseGameLayer* layer);

    void createGhost(PlayLayer* layer);
    void resetAttempt();
    void leaveLevel();

    // Watching the real player.
    void beginStep(PlayerObject* player, float dt);
    void record(PlayerObject* player, Op const& op);
    void endCollide(PlayerObject* player);
    void clickUsed(PlayerObject* player);

    // Calls made inside another recorded call are part of it.
    struct Nest {
        Nest() { InputBuffer::get().m_depth++; }
        ~Nest() { InputBuffer::get().m_depth--; }
    };

    bool testing() const { return m_testing; }
    bool isGhost(PlayerObject* player) const { return player && player == m_ghost; }
    bool ready() const { return m_ghost != nullptr; }
    Stats const& stats() const { return m_stats; }
    bool helpedThisAttempt() const { return m_helped; }

    // Only while testing on the ghost.
    void ghostDied() { m_died = true; }
    bool allowCollision(PlayerObject* player, GameObject* object);
    void rememberRing(RingObject* ring);

private:
    struct Event {
        bool down;
        int arrived;       // step it was pressed on
        int notBefore;     // a release keeps the length of a click that was held back
        int due = 0;       // step it is planned for
        int started = -1;  // step the game would have acted on it
    };
    struct Track {
        std::vector<Op> lastStep, thisStep;
        bool clickUsed = true; // the last click has done something (jump, orb, flip)
        // Learned while playing: work the game does between the calls we can see.
        int lastBottom = -1;
        int lastScaleState = 0;
        bool sawStep = false;
        bool resetsLogOutside = true;
        bool ticksStateOutside = false;
    };
    struct RingState {
        RingObject* ring;
        bool activated, activated1, activated2, isActivated, ringPowered, powered, claimTouch;
    };
    // A moment in a test to come back to.
    struct Mark {
        PlayerState state;
        size_t rings;
        bool firstStep;
    };
    enum class Outcome { Alive, Dead, Unknown }; // Unknown: reached a portal or pad

    Track* trackFor(PlayerObject* player);
    void run(GJBaseGameLayer* layer, int slot);
    void deliver(GJBaseGameLayer* layer, int slot);
    std::vector<PlayerObject*> affected(PlayLayer* layer, int slot) const;

    int decide(PlayLayer* layer, int slot, bool down, int most);
    std::vector<int> goodFrames(PlayLayer* layer, PlayerObject* player, bool down, int most);
    std::vector<int> everyFrame(int most) const;
    std::vector<int> goodFramesFlying(PlayLayer* layer, bool down, int most);
    bool landsSafely(PlayLayer* layer, bool down);
    bool livesOn(PlayLayer* layer);
    int waitForClickUse(PlayLayer* layer, int most);

    Outcome step(PlayLayer* layer);
    void hold(bool down);
    Mark mark();
    void rewind(Mark const& mark);
    void hideGhost();
    void startTest(PlayLayer* layer, PlayerObject* player);
    void endTest(PlayLayer* layer);
    void undoRings(size_t mark);

    Track m_tracks[2];
    std::deque<Event> m_queue[2]; // player 1 and player 2 buttons
    int m_now = 0;
    int m_depth = 0;
    bool m_delivering = false;
    bool m_helped = false;
    Stats m_stats;

    PlayerObject* m_ghost = nullptr;
    Track const* m_testTrack = nullptr;
    bool m_testing = false;
    bool m_ignoredDamage = false;
    bool m_firstStep = false;
    bool m_died = false;
    bool m_unknown = false;
    bool m_clickUsed = false;
    int m_budget = 0;
    std::vector<RingState> m_rings;
};
