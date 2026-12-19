#include "InputBuffer.hpp"

#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

// The text in the top left corner that shows the mod is working.
class $modify(IBCounter, PlayLayer) {
    struct Fields {
        CCLabelBMFont* label = nullptr; // owned by the UI layer
        int shown = -1;
    };

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        if (!m_uiLayer || m_fields->label) return;

        auto label = CCLabelBMFont::create("Buffer: ready", "chatFont.fnt");
        if (!label) return;
        label->setAnchorPoint({ 0.f, 1.f });
        label->setPosition({ 5.f, CCDirector::get()->getWinSize().height - 5.f });
        label->setScale(.6f);
        label->setOpacity(170);
        label->setID("counter"_spr);
        m_uiLayer->addChild(label, 100);
        m_fields->label = label;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto label = m_fields->label;
        if (!label) return;

        auto& buffer = InputBuffer::get();
        label->setVisible(buffer.config.enabled && buffer.config.showCounter);
        auto const& stats = buffer.stats();
        if (m_fields->shown == stats.count) return;
        m_fields->shown = stats.count;

        if (stats.count == 0) {
            label->setString(buffer.ready() ? "Buffer: ready" : "Buffer: could not start");
            return;
        }
        auto text = fmt::format(
            "Buffered: {} | last: {} {}f early | most: {}f",
            stats.count, stats.lastWasClick ? "click" : "release", stats.last, stats.most
        );
        label->setString(text.c_str());
    }
};
