#include "PlayerSnapshot.hpp"

using namespace geode::prelude;

void PlayerSnapshot::save(PlayerObject* player) {
#define X(field) this->field = player->field;
    IB_PLAYER_FIELDS(X)
#undef X
    m_nodePosition = player->getPosition();
    m_rotation = player->getRotation();
    for (int i = 0; i < 3; i++) {
        m_held[i] = player->m_holdingButtons[i + 1];
    }
    m_touching.clear();
    if (auto rings = player->m_touchingRings) {
        for (unsigned int i = 0; i < rings->count(); i++) {
            m_touching.push_back(rings->objectAtIndex(i));
        }
    }
}

void PlayerSnapshot::load(PlayerObject* player) const {
    // The setters also touch some of the fields below, so they go first.
    player->setPosition(m_nodePosition);
    player->setRotation(m_rotation);
    player->m_collisionLogTop->removeAllObjects();
    player->m_collisionLogBottom->removeAllObjects();
    player->m_collisionLogLeft->removeAllObjects();
    player->m_collisionLogRight->removeAllObjects();
#define X(field) player->field = this->field;
    IB_PLAYER_FIELDS(X)
#undef X
    for (int i = 0; i < 3; i++) {
        player->m_holdingButtons[i + 1] = m_held[i];
    }
    if (auto rings = player->m_touchingRings) {
        rings->removeAllObjects();
        for (auto ring : m_touching) rings->addObject(ring);
    }
    player->m_isObjectRectDirty = true;
    player->m_isOrientedBoxDirty = true;
}
