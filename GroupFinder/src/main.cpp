#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <alphalaneous.editortab_api/include/EditorTabAPI.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <sstream>
#include <limits>
#include <stdexcept>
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
    // Only objects that actually belong to the searched group(s) determine
    // the majority badge color; trigger targets are not group members.
    std::vector<GameObject*> s_colorReferenceObjects;
    size_t s_matchIndex = 0;
    std::string s_currentGroupLabel;
    constexpr int kGroupLabelTag = 0x47464C;

    void showGroupLabels(CCNode* objectLayer, ccColor3B badgeColor, ccColor3B textColor) {
        if (!objectLayer) return;

        // Replace the previous batch and show a larger, color-coded badge
        // above every matched object.
        if (auto* oldLabels = objectLayer->getChildByTag(kGroupLabelTag))
            oldLabels->removeFromParentAndCleanup(true);
        auto* labels = CCNode::create();
        if (!labels) return;
        labels->setTag(kGroupLabelTag);
        labels->setPosition({0.f, 0.f});
        labels->setZOrder(10000);
        objectLayer->addChild(labels, 10000);

        for (auto* object : s_matches) {
            if (!object) continue;
            auto* label = CCLabelBMFont::create(s_currentGroupLabel.c_str(), "bigFont.fnt");
            if (!label) continue;
            label->setAnchorPoint({0.5f, 0.5f});
            label->setScale(0.55f);
            label->setColor(textColor);

            const auto textSize = label->getContentSize();
            const float badgeWidth = std::max(34.f, textSize.width * 0.55f + 14.f);
            const float badgeHeight = std::max(28.f, textSize.height * 0.55f + 10.f);
            auto* badge = CCLayerColor::create(
                ccColor4B{badgeColor.r, badgeColor.g, badgeColor.b, 235},
                badgeWidth, badgeHeight
            );
            // Keep the indicator entirely separate from the level object:
            // place it just above the object's scaled bounds, never over its
            // sprite. This way the object's original color and appearance stay
            // fully visible.
            const auto objectSize = object->getContentSize();
            const float objectHalfHeight = objectSize.height * object->getScaleY() * 0.5f;
            const CCPoint badgeCenter{
                object->getPositionX(),
                object->getPositionY() + objectHalfHeight + badgeHeight * 0.5f + 6.f
            };
            if (!badge) {
                label->setPosition(badgeCenter);
                labels->addChild(label, 10000);
                continue;
            }
            badge->setPosition({
                badgeCenter.x - badgeWidth * 0.5f,
                badgeCenter.y - badgeHeight * 0.5f
            });
            labels->addChild(badge, 9999);
            label->setPosition(badgeCenter);
            labels->addChild(label, 10000);
        }
        labels->runAction(CCSequence::create(
            CCDelayTime::create(6.f),
            CCCallFunc::create(labels, callfunc_selector(CCNode::removeFromParent)),
            nullptr
        ));
    }
    void showSearchResults(EditorUI* ui, int groupID);
    void showMultiSearchResults(EditorUI* ui, const std::vector<int>& groupIDs);
    void jumpToMatch(size_t index);
    void openGroupIdInput(EditorUI* editor, SearchMode mode, bool multi);

    class GroupFinderMenuPopup : public geode::Popup, public TextInputDelegate {
    protected:
        EditorUI* m_editor = nullptr;
        SearchMode m_mode = SearchMode::Both;
        bool m_multi = false;
        bool m_navigation = false;
        CCTextInputNode* m_input = nullptr;
        CCLabelBMFont* m_status = nullptr;

        bool init(EditorUI* editor, SearchMode mode, bool multi, bool navigation) {
            if (!Popup::init(340.f, navigation ? 220.f : 250.f)) return false;
            m_editor = editor;
            m_mode = mode;
            m_multi = multi;
            m_navigation = navigation;

            const char* title = navigation ? "Browse Search Results" :
                multi ? "Find Multiple Groups" :
                mode == SearchMode::Members ? "Find Group Members" :
                mode == SearchMode::Targets ? "Find Targeting Triggers" : "Find Group Objects";
            this->setTitle(title);

            auto description = CCLabelBMFont::create(
                navigation ? "Move through the objects found by your last search." :
                multi ? "Enter up to 10 group IDs, separated by commas." :
                mode == SearchMode::Members ? "Find every editor object assigned to this group ID." :
                mode == SearchMode::Targets ? "Find triggers whose target fields reference this group ID." :
                "Find both group members and triggers that target this group ID.",
                "goldFont.fnt"
            );
            if (description) {
                description->setScale(0.48f);
                description->setWidth(290.f);
                description->setAlignment(kCCTextAlignmentCenter);
                description->setPosition(170.f, navigation ? 155.f : 177.f);
                m_mainLayer->addChild(description);
            }

            if (navigation) {
                m_status = CCLabelBMFont::create("", "bigFont.fnt");
                if (m_status) {
                    m_status->setScale(0.65f);
                    m_status->setPosition(170.f, 112.f);
                    m_mainLayer->addChild(m_status);
                    updateStatus();
                }
                auto menu = CCMenu::create();
                menu->setPosition(170.f, 65.f);
                auto previous = CCMenuItemSpriteExtra::create(
                    ButtonSprite::create("Previous", 90, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.55f),
                    this, menu_selector(GroupFinderMenuPopup::onPrevious)
                );
                auto next = CCMenuItemSpriteExtra::create(
                    ButtonSprite::create("Next", 90, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.55f),
                    this, menu_selector(GroupFinderMenuPopup::onNext)
                );
                if (previous) { previous->setPosition(-65.f, 0.f); menu->addChild(previous); }
                if (next) { next->setPosition(65.f, 0.f); menu->addChild(next); }
                m_mainLayer->addChild(menu);
            } else {
                m_input = CCTextInputNode::create(270.f, 30.f,
                    multi ? "e.g. 2, 15, 40" : "Enter a group ID", "bigFont.fnt");
                if (m_input) {
                    m_input->setPosition(170.f, 112.f);
                    m_input->setDelegate(this);
                    m_mainLayer->addChild(m_input);
                }

                auto menu = CCMenu::create();
                menu->setPosition(170.f, 58.f);
                auto search = CCMenuItemSpriteExtra::create(
                    ButtonSprite::create("Search", 110, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.65f),
                    this, menu_selector(GroupFinderMenuPopup::onSearch)
                );
                if (search) menu->addChild(search);
                m_mainLayer->addChild(menu);
            }
            return true;
        }

        void updateStatus() {
            if (!m_status) return;
            if (s_matches.empty()) {
                m_status->setString("No active results");
            } else {
                m_status->setString(fmt::format("Match {} of {}", s_matchIndex + 1, s_matches.size()).c_str());
            }
        }

        void onSearch(CCObject*) {
            if (!m_input) return;
            std::string raw = m_input->getString().c_str();
            if (!m_multi) {
                try {
                    size_t used = 0;
                    int id = std::stoi(raw, &used);
                    if (used != raw.size() || id <= 0 || id > 99999) throw std::invalid_argument("id");
                    showSearchResults(m_editor, id);
                } catch (...) {
                    FLAlertLayer::create("Invalid Group ID", "Enter a whole number from 1 to 99999.", "OK")->show();
                }
                return;
            }

            std::replace(raw.begin(), raw.end(), ';', ',');
            std::stringstream stream(raw);
            std::set<int> ids;
            std::string token;
            bool invalid = false;
            while (std::getline(stream, token, ',')) {
                auto first = token.find_first_not_of(" \\t\\r\\n");
                if (first == std::string::npos) continue;
                auto last = token.find_last_not_of(" \\t\\r\\n");
                token = token.substr(first, last - first + 1);
                try {
                    size_t used = 0;
                    int id = std::stoi(token, &used);
                    if (used != token.size() || id <= 0 || id > 99999) invalid = true;
                    else ids.insert(id);
                } catch (...) { invalid = true; }
            }
            if (invalid || ids.empty() || ids.size() > 10) {
                FLAlertLayer::create("Invalid Group IDs",
                    "Enter 1–10 whole-number group IDs from 1 to 99999, separated by commas.", "OK")->show();
                return;
            }
            std::vector<int> values(ids.begin(), ids.end());
            showMultiSearchResults(m_editor, values);
        }

        void onPrevious(CCObject*) {
            if (s_matches.empty()) {
                FLAlertLayer::create("Group Finder", "Search for a group first.", "OK")->show();
                return;
            }
            jumpToMatch(s_matchIndex == 0 ? s_matches.size() - 1 : s_matchIndex - 1);
            updateStatus();
        }

        void onNext(CCObject*) {
            if (s_matches.empty()) {
                FLAlertLayer::create("Group Finder", "Search for a group first.", "OK")->show();
                return;
            }
            jumpToMatch((s_matchIndex + 1) % s_matches.size());
            updateStatus();
        }

    public:
        static GroupFinderMenuPopup* create(EditorUI* editor, SearchMode mode, bool multi = false, bool navigation = false) {
            auto ret = new GroupFinderMenuPopup();
            if (ret->init(editor, mode, multi, navigation)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

    void openFinderMenu(EditorUI* editor, SearchMode mode, bool multi = false, bool navigation = false) {
        // Use Geometry Dash's native SetTextPopup for keyboard/text entry.
        // Its built-in input handling is more reliable on Android than a
        // CCTextInputNode embedded in a custom Popup.
        if (!navigation) {
            openGroupIdInput(editor, mode, multi);
            return;
        }
        auto popup = GroupFinderMenuPopup::create(editor, mode, multi, true);
        if (popup) popup->show();
        else FLAlertLayer::create("Group Finder", "Could not open this menu.", "OK")->show();
    }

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
            {"Target", trigger->m_targetGroupID},
            {"Center", trigger->m_centerGroupID},
            {"Rotate", trigger->m_rotationTargetID},
            {"Dyn Center", trigger->m_targetModCenterID},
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
        // Center the camera without selecting the object. Native editor selection
        // adds a green overlay that obscures the object's original appearance.
        s_activeEditor->centerCameraOnObject(object);
    }

    void jumpToGroupCenter() {
        if (!s_activeEditor || !s_activeEditor->m_editorLayer ||
            !s_activeEditor->m_editorLayer->m_objectLayer || s_matches.empty()) return;

        auto* objectLayer = s_activeEditor->m_editorLayer->m_objectLayer;

        // Editor objects retain their level-space position even when their
        // scene node is temporarily detached/off-screen. Do not require a
        // parent or convert through world space: both made searches depend
        // on whether the camera currently had the object in view.
        double sumX = 0.0;
        double sumY = 0.0;
        size_t validCount = 0;
        std::vector<CCPoint> positions(s_matches.size());

        for (size_t i = 0; i < s_matches.size(); ++i) {
            auto* object = s_matches[i];
            if (!object) continue;
            const auto position = object->getPosition();
            positions[i] = position;
            sumX += position.x;
            sumY += position.y;
            ++validCount;
        }
        if (!validCount) return;

        const CCPoint groupCenter{
            static_cast<float>(sumX / validCount),
            static_cast<float>(sumY / validCount)
        };

        // Center using the valid match nearest the arithmetic center. Select
        // just that anchor before invoking the editor's native camera method.
        size_t anchorIndex = s_matches.size();
        float bestDistance = std::numeric_limits<float>::max();
        for (size_t i = 0; i < s_matches.size(); ++i) {
            if (!s_matches[i]) continue;
            const float dx = positions[i].x - groupCenter.x;
            const float dy = positions[i].y - groupCenter.y;
            const float distance = dx * dx + dy * dy;
            if (distance < bestDistance) {
                bestDistance = distance;
                anchorIndex = i;
            }
        }
        if (anchorIndex >= s_matches.size()) return;

        auto* anchor = s_matches[anchorIndex];
        s_matchIndex = anchorIndex;

        // Camera centering does not require selection; avoid the editor's
        // green selection tint over the matched object.
        s_activeEditor->centerCameraOnObject(anchor);

        // Count the exact current object tint for every unique group member.
        // Trigger objects that merely target the group must not skew the result.
        std::unordered_map<unsigned int, size_t> tintCounts;
        std::unordered_map<unsigned int, ccColor3B> tintValues;
        unsigned int majorityTint = 0;
        size_t majorityCount = 0;
        for (auto* object : s_colorReferenceObjects) {
            if (!object) continue;
            const auto tint = object->getColor();
            const unsigned int key = (static_cast<unsigned int>(tint.r) << 16) |
                (static_cast<unsigned int>(tint.g) << 8) | static_cast<unsigned int>(tint.b);
            const size_t count = ++tintCounts[key];
            tintValues[key] = tint;
            // Strictly greater preserves a deterministic first-seen winner on ties.
            if (count > majorityCount) {
                majorityCount = count;
                majorityTint = key;
            }
        }
        // If the search contains only trigger targets and no group members,
        // there is no honest majority member color; use a neutral badge.
        const ccColor3B majorityColor = majorityCount
            ? tintValues.at(majorityTint) : ccColor3B{128, 128, 128};
        const double majorityLuminance = 0.2126 * majorityColor.r +
            0.7152 * majorityColor.g + 0.0722 * majorityColor.b;
        const ccColor3B markerTextColor = majorityLuminance > 140.0
            ? ccColor3B{20, 20, 20}
            : ccColor3B{255, 255, 255};

        // The badge background uses the members' exact majority tint.
        showGroupLabels(objectLayer, majorityColor, markerTextColor);

    }

    void showSearchResults(EditorUI* ui, int groupID) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) {
            FLAlertLayer::create("Group Finder", "Could not access the current editor object list.", "OK")->show();
            return;
        }
        s_activeEditor = ui;
        s_currentGroupLabel = std::to_string(groupID);
        s_matches.clear();
        s_colorReferenceObjects.clear();
        s_matchIndex = 0;
        auto objects = ui->m_editorLayer->m_objects;
        std::vector<GameObject*> members;
        std::vector<EffectGameObject*> triggers;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;
            if (hasGroup(object, groupID)) members.push_back(object);
            if (auto effect = typeinfo_cast<EffectGameObject*>(object))
                if (!matchingTargetFieldNames(effect, groupID).empty()) triggers.push_back(effect);
        }
        s_colorReferenceObjects = members;
        if (s_searchMode == SearchMode::Members || s_searchMode == SearchMode::Both)
            s_matches.insert(s_matches.end(), members.begin(), members.end());
        if (s_searchMode == SearchMode::Targets || s_searchMode == SearchMode::Both) {
            for (auto* trigger : triggers)
                if (std::find(s_matches.begin(), s_matches.end(), trigger) == s_matches.end())
                    s_matches.push_back(trigger);
        }
        if (!s_matches.empty()) jumpToGroupCenter();
        const char* modeName = s_searchMode == SearchMode::Members ? "MEMBERS" :
            s_searchMode == SearchMode::Targets ? "TARGETS" : "MEMBERS + TARGETS";
        std::string report = fmt::format("GROUP {}  |  {}\n", groupID, modeName);
        report += fmt::format("Members: {}   Targets: {}\nMatches: {}",
            members.size(), triggers.size(), s_matches.size());
        constexpr size_t shown = 3;
        if (s_searchMode == SearchMode::Members || s_searchMode == SearchMode::Both) {
            report += "\n\nMEMBERS";
            for (size_t i = 0; i < std::min(shown, members.size()); ++i) {
                auto p = members[i]->getPosition();
                report += fmt::format("\nObj {} @ {:.0f}, {:.0f}", members[i]->m_objectID, p.x, p.y);
            }
            if (members.empty()) report += "\nNone found";
            else if (members.size() > shown) report += fmt::format("\n+ {} more", members.size() - shown);
        }
        if (s_searchMode == SearchMode::Targets || s_searchMode == SearchMode::Both) {
            report += "\n\nTRIGGERS";
            for (size_t i = 0; i < std::min(shown, triggers.size()); ++i) {
                auto p = triggers[i]->getPosition();
                report += fmt::format("\n{} @ {:.0f}, {:.0f}", triggerDescription(triggers[i], groupID), p.x, p.y);
            }
            if (triggers.empty()) report += "\nNone found";
            else if (triggers.size() > shown) report += fmt::format("\n+ {} more", triggers.size() - shown);
        }
        // Search results are handled silently: jumpToGroupCenter() above
        // selects the matches and moves the camera without interrupting editing.
    }

    void showMultiSearchResults(EditorUI* ui, const std::vector<int>& groupIDs) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) {
            FLAlertLayer::create("Group Finder", "Could not access the current editor object list.", "OK")->show();
            return;
        }
        s_activeEditor = ui;
        s_currentGroupLabel.clear();
        for (size_t i = 0; i < groupIDs.size(); ++i) {
            if (i) s_currentGroupLabel += ", ";
            s_currentGroupLabel += std::to_string(groupIDs[i]);
        }
        s_matches.clear();
        s_colorReferenceObjects.clear();
        s_matchIndex = 0;
        std::unordered_map<int, size_t> memberCounts, triggerCounts;
        std::unordered_set<GameObject*> seenMatches;
        for (int id : groupIDs) { memberCounts[id] = 0; triggerCounts[id] = 0; }
        auto objects = ui->m_editorLayer->m_objects;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;
            bool matchedAnyGroup = false;
            for (int id : groupIDs) if (hasGroup(object, id)) {
                ++memberCounts[id]; matchedAnyGroup = true;
            }
            if (auto effect = typeinfo_cast<EffectGameObject*>(object)) {
                auto fields = getGroupTargetFields(effect);
                for (int id : groupIDs) {
                    bool match = std::any_of(fields.begin(), fields.end(),
                        [id](TargetField const& field) { return field.value == id; });
                    if (match) { ++triggerCounts[id]; matchedAnyGroup = true; }
                }
            }
            bool isMemberOfSearchedGroup = false;
            for (int id : groupIDs) if (hasGroup(object, id)) isMemberOfSearchedGroup = true;
            if (isMemberOfSearchedGroup) s_colorReferenceObjects.push_back(object);
            if (matchedAnyGroup && seenMatches.insert(object).second) s_matches.push_back(object);
        }
        if (!s_matches.empty()) jumpToGroupCenter();
        std::string report = "MULTI-GROUP SEARCH";
        for (size_t i = 0; i < std::min<size_t>(5, groupIDs.size()); ++i) {
            int id = groupIDs[i];
            report += fmt::format("\nG{}: {}M / {}T", id, memberCounts[id], triggerCounts[id]);
        }
        if (groupIDs.size() > 5) report += fmt::format("\n+ {} more groups", groupIDs.size() - 5);
        report += fmt::format("\n\n{} unique matches", s_matches.size());
        // Keep the multi-group search non-modal as well; the camera has
        // already moved to the center of all matching objects.
    }

    class GroupSearchDelegate : public SetTextPopupDelegate {
    public:
        EditorUI* editor = nullptr;
        SearchMode mode = SearchMode::Both;
        bool multi = false;

        void setTextPopupClosed(SetTextPopup*, gd::string text) override {
            std::string raw = text.c_str();
            s_searchMode = mode;
            if (!multi) {
                try {
                    size_t used = 0;
                    int id = std::stoi(raw, &used);
                    if (used != raw.size() || id <= 0 || id > 99999)
                        throw std::invalid_argument("group id");
                    s_searchMode = mode;
                    showSearchResults(editor, id);
                } catch (...) {
                    FLAlertLayer::create("Invalid Group ID",
                        "Enter a whole number from 1 to 99999.", "OK")->show();
                }
                return;
            }

            std::replace(raw.begin(), raw.end(), ';', ',');
            std::stringstream stream(raw);
            std::set<int> ids;
            std::string token;
            bool invalid = false;
            while (std::getline(stream, token, ',')) {
                auto first = token.find_first_not_of(" \\t\\r\\n");
                if (first == std::string::npos) continue;
                auto last = token.find_last_not_of(" \\t\\r\\n");
                token = token.substr(first, last - first + 1);
                try {
                    size_t used = 0;
                    int id = std::stoi(token, &used);
                    if (used != token.size() || id <= 0 || id > 99999) invalid = true;
                    else ids.insert(id);
                } catch (...) { invalid = true; }
            }
            if (invalid || ids.empty() || ids.size() > 10) {
                FLAlertLayer::create("Invalid Group IDs",
                    "Enter 1–10 whole-number IDs from 1 to 99999, separated by commas.", "OK")->show();
                return;
            }
            std::vector<int> values(ids.begin(), ids.end());
            showMultiSearchResults(editor, values);
        }
    };

    GroupSearchDelegate s_groupSearchDelegate;

    void openGroupIdInput(EditorUI* editor, SearchMode mode, bool multi) {
        if (!editor) return;
        s_activeEditor = editor;
        s_groupSearchDelegate.editor = editor;
        s_groupSearchDelegate.mode = mode;
        s_groupSearchDelegate.multi = multi;
        auto popup = SetTextPopup::create(
            "",
            multi ? "Enter group IDs (e.g. 2, 15, 40)" : "Enter a group ID",
            multi ? 64 : 5,
            multi ? "Find Multiple Groups" :
                mode == SearchMode::Members ? "Find Group Members" :
                mode == SearchMode::Targets ? "Find Targeting Triggers" : "Find Group Objects",
            "Search",
            false,
            0.f
        );
        if (!popup) {
            FLAlertLayer::create("Group Finder", "Could not open the ID entry popup.", "OK")->show();
            return;
        }
        popup->m_delegate = &s_groupSearchDelegate;
        popup->show();
    }
}

class $modify(GroupFinderEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        s_activeEditor = this;
        s_matches.clear();
        s_matchIndex = 0;

        // Register Group Finder using the v2.1.10 EditorTab API callback interface.
        alpha::editor_tabs::addTab(
            "group-finder"_spr,
            alpha::editor_tabs::BUILD,
            [this]() -> CCNode* {
                // EditorTab API v2 expects an EditButtonBar for BUILD-mode tabs.
                // A free-positioned CCMenu is added to EditorUI's origin and ends
                // up outside the visible toolbar area on many screen sizes.
                std::array<geode::Ref<CCNode>, 5> items;

                auto makeTool = [this](const char* label, cocos2d::SEL_MenuHandler callback) -> geode::Ref<CCNode> {
                    auto sprite = ButtonSprite::create(label, 82, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.52f);
                    if (!sprite) return nullptr;
                    auto item = CCMenuItemSpriteExtra::create(sprite, this, callback);
                    if (!item) return nullptr;
                    return geode::Ref<CCNode>(item);
                };

                items[0] = makeTool("Find All", menu_selector(GroupFinderEditorUI::onSearchBoth));
                items[1] = makeTool("Members", menu_selector(GroupFinderEditorUI::onSearchMembers));
                items[2] = makeTool("Triggers", menu_selector(GroupFinderEditorUI::onSearchTargets));
                items[3] = makeTool("Multi-Group", menu_selector(GroupFinderEditorUI::onMultiSearch));
                items[4] = makeTool("Browse Results", menu_selector(GroupFinderEditorUI::onBrowseResults));

                if (std::any_of(items.begin(), items.end(), [](auto const& item) { return !item; }))
                    return nullptr;

                return alpha::editor_tabs::createEditButtonBar(items);
            },
            []() -> CCNode* {
                auto icon = CCLabelBMFont::create("GF", "bigFont.fnt");
                if (icon) icon->setScale(0.55f);
                return icon;
            }
        );

        return true;
    }

    void openGroupInput(SearchMode mode) {
        s_searchMode = mode;
        openFinderMenu(this, mode);
    }

    void onSearchBoth(CCObject*) { openGroupInput(SearchMode::Both); }
    void onSearchMembers(CCObject*) { openGroupInput(SearchMode::Members); }
    void onSearchTargets(CCObject*) { openGroupInput(SearchMode::Targets); }
    void onMultiSearch(CCObject*) { openFinderMenu(this, SearchMode::Both, true); }
    void onBrowseResults(CCObject*) { openFinderMenu(this, SearchMode::Both, false, true); }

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

};

