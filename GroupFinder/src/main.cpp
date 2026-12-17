#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <sstream>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace {
    enum class SearchMode {
        Members,
        Targets,
        Both,
    };

    SearchMode s_searchMode = SearchMode::Both;
    bool s_waitingForGroupSearch = false;
    EditorUI* s_activeEditor = nullptr;
    std::vector<GameObject*> s_matches;
    size_t s_matchIndex = 0;

    class MultiSearchDelegate;
    MultiSearchDelegate* s_multiSearchDelegate = nullptr;

    struct TargetField {
        const char* name;
        int value;
    };

    std::vector<TargetField> getGroupTargetFields(EffectGameObject* trigger) {
        std::vector<TargetField> fields;
        if (!trigger) return fields;

        const std::array<TargetField, 4> known = {{
            {"Target Group", trigger->m_targetGroupID},
            {"Center Group", trigger->m_centerGroupID},
            {"Rotation Target", trigger->m_rotationTargetID},
            {"Dynamic Center", trigger->m_targetModCenterID},
        }};

        for (auto const& field : known) {
            if (field.value > 0) fields.push_back(field);
        }
        return fields;
    }

    bool hasGroup(GameObject* object, int groupID) {
        if (!object || !object->m_groups || object->m_groupCount <= 0) return false;
        auto count = std::min<int>(object->m_groupCount, 10);
        for (int i = 0; i < count; ++i) {
            if ((*object->m_groups)[i] == groupID) return true;
        }
        return false;
    }

    std::vector<std::string> matchingTargetFieldNames(EffectGameObject* trigger, int groupID) {
        std::vector<std::string> names;
        for (auto const& field : getGroupTargetFields(trigger)) {
            if (field.value == groupID) names.emplace_back(field.name);
        }
        return names;
    }

    std::string triggerDescription(EffectGameObject* trigger, int groupID) {
        auto fields = matchingTargetFieldNames(trigger, groupID);
        std::string result = fmt::format("Trigger ID {}", trigger->m_objectID);
        if (!fields.empty()) {
            result += " — ";
            for (size_t i = 0; i < fields.size(); ++i) {
                if (i) result += ", ";
                result += fields[i];
            }
        }
        return result;
    }

    void jumpToMatch(size_t index) {
        if (!s_activeEditor || s_matches.empty() || index >= s_matches.size()) return;
        auto object = s_matches[index];
        if (!object) return;

        s_matchIndex = index;
        s_activeEditor->centerCameraOnObject(object);

        auto selected = CCArray::create();
        if (selected) {
            selected->addObject(object);
            s_activeEditor->changeSelectedObjects(selected, true);
        }
    }

    void showSearchResults(EditorUI* ui, int groupID) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) {
            FLAlertLayer::create("Group Finder", "Could not access the current editor object list.", "OK")->show();
            return;
        }

        s_activeEditor = ui;
        s_matches.clear();
        s_matchIndex = 0;

        auto objects = ui->m_editorLayer->m_objects;
        std::vector<GameObject*> members;
        std::vector<EffectGameObject*> triggers;

        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;

            if (hasGroup(object, groupID)) members.push_back(object);

            if (auto effect = typeinfo_cast<EffectGameObject*>(object)) {
                if (!matchingTargetFieldNames(effect, groupID).empty()) triggers.push_back(effect);
            }
        }

        if (s_searchMode == SearchMode::Members || s_searchMode == SearchMode::Both) {
            s_matches.insert(s_matches.end(), members.begin(), members.end());
        }
        if (s_searchMode == SearchMode::Targets || s_searchMode == SearchMode::Both) {
            for (auto* trigger : triggers) {
                if (std::find(s_matches.begin(), s_matches.end(), trigger) == s_matches.end()) {
                    s_matches.push_back(trigger);
                }
            }
        }
        if (!s_matches.empty()) s_matchIndex = s_matches.size() - 1;

        std::string modeName = s_searchMode == SearchMode::Members ? "Group members" :
            s_searchMode == SearchMode::Targets ? "Trigger targets" : "Group members + trigger targets";
        std::string report = fmt::format(
            "Group ID: {}\nSearch: {}\n\nObjects assigned to group: {}\nTriggers targeting group: {}\nNavigable matches: {}\n",
            groupID, modeName, members.size(), triggers.size(), s_matches.size()
        );

        if (s_searchMode == SearchMode::Members || s_searchMode == SearchMode::Both) {
            report += "\nGROUP MEMBERS (first 6):\n";
            for (size_t i = 0; i < std::min<size_t>(members.size(), 6); ++i) {
                auto p = members[i]->getPosition();
                report += fmt::format("• Object ID {} at ({:.0f}, {:.0f})\n",
                    members[i]->m_objectID, p.x, p.y);
            }
            if (members.empty()) report += "No group members found.\n";
            if (members.size() > 6) report += fmt::format("…and {} more.\n", members.size() - 6);
        }

        if (s_searchMode == SearchMode::Targets || s_searchMode == SearchMode::Both) {
            report += "\nTRIGGERS TARGETING THIS GROUP (first 6):\n";
            for (size_t i = 0; i < std::min<size_t>(triggers.size(), 6); ++i) {
                auto p = triggers[i]->getPosition();
                report += fmt::format("• {} at ({:.0f}, {:.0f})\n",
                    triggerDescription(triggers[i], groupID), p.x, p.y);
            }
            if (triggers.empty()) report += "No targeting triggers found in the supported target fields.\n";
            if (triggers.size() > 6) report += fmt::format("…and {} more.\n", triggers.size() - 6);
        }

        report += "\nUse Prev / Next in the editor toolbar to select and center the camera on matches.";
        FLAlertLayer::create("Group Finder Results", report, "Close")->show();
    }

    void showMultiSearchResults(EditorUI* ui, const std::vector<int>& groupIDs) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) {
            FLAlertLayer::create("Group Finder", "Could not access the current editor object list.", "OK")->show();
            return;
        }

        s_activeEditor = ui;
        s_matches.clear();
        s_matchIndex = 0;

        std::unordered_map<int, size_t> memberCounts;
        std::unordered_map<int, size_t> triggerCounts;
        std::unordered_set<GameObject*> seenMatches;
        for (int groupID : groupIDs) {
            memberCounts[groupID] = 0;
            triggerCounts[groupID] = 0;
        }

        auto objects = ui->m_editorLayer->m_objects;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;

            bool matchedAnyGroup = false;
            for (int groupID : groupIDs) {
                if (hasGroup(object, groupID)) {
                    ++memberCounts[groupID];
                    matchedAnyGroup = true;
                }
            }

            if (auto effect = typeinfo_cast<EffectGameObject*>(object)) {
                auto targetFields = getGroupTargetFields(effect);
                for (int groupID : groupIDs) {
                    bool targetsGroup = std::any_of(targetFields.begin(), targetFields.end(),
                        [groupID](TargetField const& field) { return field.value == groupID; });
                    if (targetsGroup) {
                        ++triggerCounts[groupID];
                        matchedAnyGroup = true;
                    }
                }
            }

            if (matchedAnyGroup && seenMatches.insert(object).second) {
                s_matches.push_back(object);
            }
        }

        if (!s_matches.empty()) s_matchIndex = s_matches.size() - 1;
        std::string report = "MULTI-GROUP SEARCH (single level scan)\n\n";
        for (int groupID : groupIDs) {
            report += fmt::format("Group {}: {} members, {} targeting triggers\n",
                groupID, memberCounts[groupID], triggerCounts[groupID]);
        }
        report += fmt::format(
            "\nUnique navigable objects: {}\nUse Prev / Next to select and center the camera on each match.",
            s_matches.size());
        FLAlertLayer::create("Group Finder — Multi Search", report, "Close")->show();
    }

    class MultiSearchDelegate : public SetTextPopupDelegate {
    public:
        void setTextPopupClosed(SetTextPopup*, gd::string text) override {
            std::string raw = text.c_str();
            std::replace(raw.begin(), raw.end(), ';', ',');
            std::stringstream stream(raw);
            std::set<int> uniqueIDs;
            std::vector<std::string> invalidTokens;
            std::string token;
            while (std::getline(stream, token, ',')) {
                auto first = token.find_first_not_of(" \t\r\n");
                if (first == std::string::npos) continue;
                auto last = token.find_last_not_of(" \t\r\n");
                token = token.substr(first, last - first + 1);
                try {
                    size_t used = 0;
                    int id = std::stoi(token, &used);
                    if (used == token.size() && id > 0 && id <= 99999) {
                        uniqueIDs.insert(id);
                    } else {
                        invalidTokens.push_back(token);
                    }
                } catch (...) {
                    invalidTokens.push_back(token);
                }
            }
            if (!invalidTokens.empty()) {
                std::string message = "These entries are not valid group IDs (use whole numbers from 1 to 99999):\n";
                for (size_t i = 0; i < std::min<size_t>(invalidTokens.size(), 8); ++i) {
                    message += "• " + invalidTokens[i] + "\n";
                }
                if (invalidTokens.size() > 8) {
                    message += fmt::format("…and {} more invalid entries.", invalidTokens.size() - 8);
                }
                FLAlertLayer::create("Group Finder — Invalid IDs", message, "OK")->show();
                return;
            }
            if (uniqueIDs.empty()) {
                FLAlertLayer::create("Group Finder", "Enter one or more valid group IDs separated by commas (example: 2, 15, 40).", "OK")->show();
                return;
            }
            if (uniqueIDs.size() > 10) {
                FLAlertLayer::create("Group Finder", "Please search 10 group IDs or fewer at a time.", "OK")->show();
                return;
            }
            std::vector<int> ids(uniqueIDs.begin(), uniqueIDs.end());
            showMultiSearchResults(s_activeEditor, ids);
        }
    };
}

class $modify(GroupFinderEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        s_activeEditor = this;
        s_matches.clear();
        s_matchIndex = 0;

        auto menu = CCMenu::create();
        menu->setID("group-finder-menu"_spr);
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        const bool compact = winSize.width < 620.f;
        menu->setPosition({winSize.width / 2.f, compact ? 58.f : 42.f});
        auto addButton = [this, menu, compact](const char* label, float x, float y,
                                               cocos2d::SEL_MenuHandler callback) {
            auto sprite = ButtonSprite::create(label, 68, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.62f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, callback);
            menu->addChild(button);
            button->setScale(compact ? 0.88f : 1.f);
            button->setPosition({x, y});
        };
        if (compact) {
            addButton("Groups", -112.f, 17.f, menu_selector(GroupFinderEditorUI::onSearchBoth));
            addButton("Members", 0.f, 17.f, menu_selector(GroupFinderEditorUI::onSearchMembers));
            addButton("Targets", 112.f, 17.f, menu_selector(GroupFinderEditorUI::onSearchTargets));
            addButton("Multi", -112.f, -17.f, menu_selector(GroupFinderEditorUI::onMultiSearch));
            addButton("Prev", 0.f, -17.f, menu_selector(GroupFinderEditorUI::onPreviousMatch));
            addButton("Next", 112.f, -17.f, menu_selector(GroupFinderEditorUI::onNextMatch));
        } else {
            addButton("Groups", -210.f, 0.f, menu_selector(GroupFinderEditorUI::onSearchBoth));
            addButton("Members", -126.f, 0.f, menu_selector(GroupFinderEditorUI::onSearchMembers));
            addButton("Targets", -42.f, 0.f, menu_selector(GroupFinderEditorUI::onSearchTargets));
            addButton("Multi", 42.f, 0.f, menu_selector(GroupFinderEditorUI::onMultiSearch));
            addButton("Prev", 126.f, 0.f, menu_selector(GroupFinderEditorUI::onPreviousMatch));
            addButton("Next", 210.f, 0.f, menu_selector(GroupFinderEditorUI::onNextMatch));
        }

        this->addChild(menu, 100);
        return true;
    }

    void openGroupInput(SearchMode mode) {
        s_searchMode = mode;
        auto popup = SetIDPopup::create(
            1, 1, 99999, "Find Group ID", "Search", false, 1, 0.f, true, true
        );
        if (!popup) {
            FLAlertLayer::create("Group Finder", "Could not open the group ID input.", "OK")->show();
            return;
        }
        popup->m_delegate = this;
        s_waitingForGroupSearch = true;
        popup->show();
    }

    void onSearchBoth(CCObject*) { openGroupInput(SearchMode::Both); }
    void onSearchMembers(CCObject*) { openGroupInput(SearchMode::Members); }
    void onSearchTargets(CCObject*) { openGroupInput(SearchMode::Targets); }
    void onMultiSearch(CCObject*);

    void onPreviousMatch(CCObject*) {
        if (s_matches.empty()) {
            FLAlertLayer::create("Group Finder", "Search for a group first.", "OK")->show();
            return;
        }
        auto next = s_matchIndex == 0 ? s_matches.size() - 1 : s_matchIndex - 1;
        jumpToMatch(next);
    }

    void onNextMatch(CCObject*) {
        if (s_matches.empty()) {
            FLAlertLayer::create("Group Finder", "Search for a group first.", "OK")->show();
            return;
        }
        jumpToMatch((s_matchIndex + 1) % s_matches.size());
    }

    void setIDPopupClosed(SetIDPopup* popup, int value) {
        EditorUI::setIDPopupClosed(popup, value);
        if (!s_waitingForGroupSearch) return;
        s_waitingForGroupSearch = false;
        if (value > 0) showSearchResults(this, value);
    }
};

void GroupFinderEditorUI::onMultiSearch(CCObject*) {
    if (!s_multiSearchDelegate) s_multiSearchDelegate = new MultiSearchDelegate();
    auto popup = SetTextPopup::create("", "Example: 2, 15, 40", 100, "Find Multiple Groups", "Search", false, 0.f);
    if (!popup) {
        FLAlertLayer::create("Group Finder", "Could not open the multi-group input.", "OK")->show();
        return;
    }
    popup->m_delegate = s_multiSearchDelegate;
    popup->show();
}
