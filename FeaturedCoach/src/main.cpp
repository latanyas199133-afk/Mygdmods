#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

using namespace geode::prelude;

namespace {
    struct LevelStats {
        int total = 0;
        int triggers = 0;
        int spikes = 0;
        int grouped = 0;
        int ungroupedTriggers = 0;
        float minX = 0.f;
        float maxX = 0.f;
        std::array<int, 8> sections{};
    };

    LevelStats analyzeLevel(LevelEditorLayer* layer) {
        LevelStats stats;
        auto objects = layer ? layer->getAllObjects() : nullptr;
        if (!objects || objects->count() == 0) return stats;

        bool first = true;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;

            ++stats.total;
            if (object->m_isTrigger) {
                ++stats.triggers;
                if (!object->m_groups || object->m_groupCount == 0) {
                    ++stats.ungroupedTriggers;
                }
            }
            if (object->m_objectID == 8) ++stats.spikes;
            if (object->m_groups && object->m_groupCount > 0) ++stats.grouped;

            float x = object->getPositionX();
            if (first) {
                stats.minX = stats.maxX = x;
                first = false;
            } else {
                stats.minX = std::min(stats.minX, x);
                stats.maxX = std::max(stats.maxX, x);
            }
        }

        float width = std::max(1.f, stats.maxX - stats.minX);
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;
            int section = static_cast<int>(
                std::clamp((object->getPositionX() - stats.minX) / width * 8.f, 0.f, 7.f)
            );
            ++stats.sections[static_cast<size_t>(section)];
        }
        return stats;
    }

    std::string makeReport(LevelStats const& s) {
        if (s.total == 0) {
            return "No level objects were found. Open a level in the editor and run the scan again.";
        }

        int minSection = *std::min_element(s.sections.begin(), s.sections.end());
        int maxSection = *std::max_element(s.sections.begin(), s.sections.end());
        float triggerPercent = 100.f * static_cast<float>(s.triggers) / static_cast<float>(s.total);
        float groupedPercent = 100.f * static_cast<float>(s.grouped) / static_cast<float>(s.total);

        std::string report = fmt::format(
            "STRUCTURE\n"
            "Objects: {}\n"
            "Triggers: {} ({:.1f}%)\n"
            "Spikes: {}\n"
            "Objects assigned to groups: {} ({:.1f}%)\n"
            "Triggers with no group assignment: {}\n"
            "Horizontal span: {:.0f} editor units\n\n"
            "SECTION DISTRIBUTION\n",
            s.total, s.triggers, triggerPercent, s.spikes, s.grouped, groupedPercent,
            s.ungroupedTriggers, s.maxX - s.minX
        );

        for (size_t i = 0; i < s.sections.size(); ++i) {
            report += fmt::format("Section {}: {} objects\n", i + 1, s.sections[i]);
        }

        report += "\nREVIEW NOTES\n";
        if (maxSection > std::max(30, minSection * 4)) {
            report += "- Object density varies sharply. Check whether busy sections feel cluttered and sparse sections feel unfinished.\n";
        } else {
            report += "- Object density is relatively even across the level's horizontal span. Still inspect pacing and visual variety by eye.\n";
        }
        if (s.ungroupedTriggers > 0) {
            report += fmt::format("- {} triggers have no group assignment. Verify whether each one needs a target group; some trigger types do not.\n", s.ungroupedTriggers);
        }
        if (triggerPercent > 35.f) {
            report += "- The trigger share is high. Check that effects support the gameplay instead of obscuring it.\n";
        }
        if (s.spikes == 0) {
            report += "- No standard spike objects were detected. Confirm that hazards and gameplay readability are intentional.\n";
        }
        report += "\nThis is a structural checklist, NOT a real rating prediction. Only moderators can award Featured.";
        return report;
    }
}

class $modify(FeaturedCoachEditorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto menu = CCMenu::create();
        menu->setID("featured-coach-menu"_spr);
        auto size = CCDirector::sharedDirector()->getWinSize();
        menu->setPosition({size.width - 62.f, size.height - 42.f});
        menu->setZOrder(10000);

        auto tile = CCLayerColor::create({48, 132, 103, 245}, 112.f, 26.f);
        auto label = CCLabelBMFont::create("FEATURE CHECK", "bigFont.fnt");
        label->setScale(.27f);
        label->setPosition({56.f, 13.f});
        tile->addChild(label);

        auto button = CCMenuItemSpriteExtra::create(
            tile, this, menu_selector(FeaturedCoachEditorUI::runFeatureCheck)
        );
        button->setID("featured-coach-button"_spr);
        menu->addChild(button);
        this->addChild(menu, 10000);
        return true;
    }

    void runFeatureCheck(CCObject*) {
        auto stats = analyzeLevel(m_editorLayer);
        FLAlertLayer::create("FEATURED COACH — LEVEL REVIEW", makeReport(stats), "CLOSE")->show();
    }
};
