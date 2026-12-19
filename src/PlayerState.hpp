#pragma once

#include <Geode/Geode.hpp>

#include <array>
#include <vector>

// Everything that decides how a player moves, for copying it onto the hidden test player.
// Looks (sprites, particles, trails) are left out on purpose.
#define IB_PLAYER_FIELDS(X) \
    /* game mode */ \
    X(m_isShip) X(m_isBird) X(m_isBall) X(m_isDart) X(m_isRobot) X(m_isSpider) X(m_isSwing) \
    X(m_vehicleSize) X(m_isSideways) X(m_isPlatformer) X(m_isSecondPlayer) \
    X(m_enable22Changes) X(m_enableImpulseFix) X(m_fixGravityBug) X(m_reverseSync) \
    X(m_disablePlayerSqueeze) X(m_maybeCanRunIntoBlocks) X(m_hasEverJumped) X(m_hasEverHitRing) \
    X(m_lastActivatedPortal) X(m_lastPortalPos) X(m_jumpRelatedAC2) X(m_playerSpeedAC) \
    /* position */ \
    X(m_position) X(m_positionX) X(m_positionY) X(m_lastPosition) X(m_lastPlayerPos) \
    X(m_lastGroundedPos) X(m_totalTime) X(m_lastMovedTime) X(m_diagonalYStep) X(m_fallStartY) \
    /* vertical movement */ \
    X(m_yVelocity) X(m_fallSpeed) X(m_yVelocityBeforeSlope) X(m_groundYVelocity) \
    X(m_yVelocityRelated) X(m_yStart) X(m_gravity) X(m_gravityMod) X(m_isUpsideDown) \
    X(m_isRising) X(m_hasStartedFalling) X(m_lastJumpTime) X(m_lastFlipTime) \
    X(m_lastSpiderFlipTime) X(m_lastLandTime) X(m_gameModeChangedTime) \
    /* horizontal movement */ \
    X(m_speedMultiplier) X(m_playerSpeed) X(m_accelerationOrSpeed) X(m_isAccelerating) \
    X(m_platformerXVelocity) X(m_decelerationRamp) X(m_isGoingLeft) X(m_reverseCooldown) \
    X(m_maybeReverseSpeed) X(m_reverseSyncStep) X(m_holdingRight) X(m_holdingLeft) \
    X(m_leftPressedFirst) X(m_platformXMove) X(m_hasPlatformMomentum) X(m_platformMomentum) \
    X(m_platformRideTime) X(m_changedDirectionsTime) X(m_isMoving) X(m_isSliding) X(m_isOnIce) \
    X(m_lastGroundXDeltaTime) X(m_decreaseBoostSlide) X(m_affectedByForces) \
    /* ground and collision */ \
    X(m_isOnGround) X(m_touchingGround) X(m_wasTouchingGround) X(m_landedSinceFlip) \
    X(m_wasCollidingTopOrBottom) X(m_collidingBetweenSteps) X(m_maybeIsColliding) \
    X(m_lastCollisionBottom) X(m_lastCollisionTop) X(m_lastCollisionLeft) X(m_lastCollisionRight) \
    X(m_prevCollisionBottom) X(m_prevCollisionTop) \
    X(m_collidedTopMinY) X(m_collidedBottomMaxY) X(m_collidedLeftMaxX) X(m_collidedRightMinX) \
    X(m_maybeLastGroundObject) X(m_preLastGroundObject) X(m_lastGroundObject) X(m_collidedObject) \
    X(m_collidingWithLeft) X(m_collidingWithRight) X(m_objectSnappedTo) X(m_snapDistance) \
    X(m_specialGroundHit) X(m_groundObjectMaterial) X(m_isOutOfBounds) \
    X(m_scaleXRelated2) X(m_scaleXRelated3) X(m_scaleXRelated4) X(m_scaleXRelated5) \
    /* slopes */ \
    X(m_slopeStartTime) X(m_slopeEndTime) X(m_currentSlope) X(m_currentSlope2) \
    X(m_currentPotentialSlope) X(m_noPotentialSlope) X(m_potentialSlopeMap) \
    X(m_slopeAngle) X(m_slopeAngleRadians) X(m_slopeSlidingMaybeRotated) \
    X(m_isCollidingWithSlope) X(m_collidingWithSlopeId) X(m_slopeCenterOffset) X(m_slopeIsDownhill) \
    X(m_slopeRotation) X(m_currentSlopeYVelocity) X(m_lastSlopeSnapY) X(m_lastSlopeSnapOffset) \
    X(m_lastSlopeSnapAtFarEdge) X(m_lastSlopeSnapAtNearEdge) X(m_isCurrentSlopeTop) \
    X(m_isOnSlope) X(m_wasOnSlope) X(m_slopeVelocity) X(m_slopeResnapped) X(m_forcedSlopeSlide) \
    X(m_slopeSpeedBonus) X(m_slopeJumpCount) X(m_slopeJumpResetTime) X(m_forcedSlideLeft) \
    X(m_forcedSlideRight) X(m_lastSlideLeft) X(m_slideSlopeAngle) \
    /* input, orbs and pads */ \
    X(m_jumpBuffered) X(m_wasJumpBuffered) X(m_stateRingJump) X(m_wasRobotJump) X(m_fixRobotJump) \
    X(m_stateJumpBuffered) X(m_statePreJump) X(m_touchedRing) X(m_touchedCustomRing) \
    X(m_touchedGravityPortal) X(m_touchedPad) X(m_brokeBlockSincePress) X(m_ringJumpedSincePress) \
    X(m_usedRingThisStep) X(m_usedRings) X(m_touchedRings) \
    /* dash */ \
    X(m_isDashing) X(m_dashX) X(m_dashY) X(m_dashAngle) X(m_dashStartTime) X(m_dashRing) \
    /* J, D, S, H, F and force blocks */ \
    X(m_stateOnGround) X(m_stateBoostY) X(m_stateBoostX) X(m_stateNoWallPush) X(m_stateScale) \
    X(m_stateNoAutoJump) X(m_stateDartSlide) X(m_stateHitHead) X(m_stateFlipGravity) \
    X(m_stateForce) X(m_stateForceVector) X(m_touchedForceIds) \
    /* rotation */ \
    X(m_rotationSpeed) X(m_rotateSpeed) X(m_isRotating) X(m_isBallRotating) X(m_ballSpinning) \
    X(m_ballRollSpeed) X(m_lastRotation)

class PlayerState {
public:
    void save(PlayerObject* player);
    void load(PlayerObject* player) const;

private:
#define X(field) decltype(PlayerObject::field) field {};
    IB_PLAYER_FIELDS(X)
#undef X
    cocos2d::CCPoint m_nodePosition;
    float m_rotation = 0.f;
    std::array<bool, 3> m_held {};
    std::vector<cocos2d::CCObject*> m_touching; // orbs; owned by the level
};
