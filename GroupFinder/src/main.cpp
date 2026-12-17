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

    bool isGroupIndicatorEnabled() {
        return Mod::get()->getSavedValue<bool>("show-group-indicator", true);
    }

    void clearGroupLabels(CCNode* objectLayer) {
        if (!objectLayer) return;
        if (auto* oldLabels = objectLayer->getChildByTag(kGroupLabelTag))
            oldLabels->removeFromParentAndCleanup(true);
    }

    void showGroupLabels(CCNode* objectLayer) {
        if (!objectLayer) return;

        // Replace any previous overlay before drawing the current search.
        clearGroupLabels(objectLayer);
        if (!isGroupIndicatorEnabled()) return;

        // Show only the group number. There is deliberately no badge,
        // panel, fill, or colored shape behind the indicator.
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
            // Choose a readable text color from this object's own brightness.
            // Relative luminance is calculated from its current RGB tint.
            const auto objectTint = object->getColor();
            const float brightness = (0.299f * objectTint.r +
                0.587f * objectTint.g + 0.114f * objectTint.b) / 255.f;
            label->setColor(brightness >= 0.5f
                ? ccColor3B{20, 20, 20}
                : ccColor3B{255, 255, 255});

            // Place the number directly on the object, centered at its position.
            const CCPoint labelPosition{
                object->getPositionX(),
                object->getPositionY()
            };
            label->setPosition(labelPosition);
            labels->addChild(label, 10000);
        }
        labels->runAction(CCSequence::create(
            CCDelayTime::create(6.f),
            CCCallFunc::create(labels, callfunc_selector(CCNode::removeFromParent)),
            nullptr
        ));
    }
    class GroupFinderInfoHandler : public CCNode {
    protected:
        std::string m_title;
        std::string m_description;
    public:
        static GroupFinderInfoHandler* create(const char* title, const char* description) {
            auto ret = new GroupFinderInfoHandler();
            ret->m_title = title ? title : "Info";
            ret->m_description = description ? description : "";
            ret->autorelease();
            return ret;
        }

        void onInfo(CCObject*) {
            FLAlertLayer::create(m_title.c_str(), m_description.c_str(), "OK")->show();
        }
    };

    void addGroupFinderInfoButton(CCNode* popup, const char* title, const char* description) {
        if (!popup) return;
        auto handler = GroupFinderInfoHandler::create(title, description);
        auto menu = CCMenu::create();
        // Use Geometry Dash's native info icon instead of a text-letter button.
        auto sprite = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
        if (sprite) sprite->setScale(0.75f);
        auto item = CCMenuItemSpriteExtra::create(
            sprite, handler, menu_selector(GroupFinderInfoHandler::onInfo));
        if (!menu || !item) return;
        popup->addChild(handler);
        menu->addChild(item);
        menu->setPosition({22.f, popup->getContentSize().height - 24.f});
        popup->addChild(menu, 1000);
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
            addGroupFinderInfoButton(this,
                navigation ? "Browse Search Results" : multi ? "Find Multiple Groups" :
                mode == SearchMode::Members ? "Find Group Members" :
                mode == SearchMode::Targets ? "Find Targeting Triggers" : "Find Group Objects",
                navigation ? "Moves between the results from your most recent search." :
                multi ? "Searches up to 10 group IDs at once." :
                mode == SearchMode::Members ? "Finds objects assigned to the entered group ID." :
                mode == SearchMode::Targets ? "Finds triggers that reference the entered group ID in a target field." :
                "Finds objects assigned to the group ID and triggers that target it.");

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
                    ButtonSprite::create("Previous", 96, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.56f),
                    this, menu_selector(GroupFinderMenuPopup::onPrevious)
                );
                auto next = CCMenuItemSpriteExtra::create(
                    ButtonSprite::create("Next", 96, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.56f),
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
                    ButtonSprite::create("Search", 104, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.56f),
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
                m_status->setColor({190, 190, 190});
            } else {
                m_status->setString(fmt::format("Match {} of {}", s_matchIndex + 1, s_matches.size()).c_str());
                m_status->setColor({125, 235, 145});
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
                if (first == std::string::npos) { invalid = true; continue; }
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

        // Each number chooses black or white independently from its own object's brightness.
        showGroupLabels(objectLayer);

    }

    void showSearchResults(EditorUI* ui, int groupID) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) {
            FLAlertLayer::create("Group Finder", "Could not access the current editor object list.", "OK")->show();
            return;
        }
        s_activeEditor = ui;
        // A new search replaces the previous result set, including its labels.
        clearGroupLabels(ui->m_editorLayer->m_objectLayer);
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
        // Clear labels from the previous query even when this query finds nothing.
        clearGroupLabels(ui->m_editorLayer->m_objectLayer);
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

    const char* getRecentKey(SearchMode mode, bool multi) {
        return multi ? "recent-multi-group-searches" :
            mode == SearchMode::Members ? "recent-members-group-ids" :
            mode == SearchMode::Targets ? "recent-triggers-group-ids" :
            "recent-find-all-group-ids";
    }

    std::vector<std::string> getRecentEntries(SearchMode mode, bool multi) {
        std::vector<std::string> entries;
        auto saved = Mod::get()->getSavedValue<std::string>(getRecentKey(mode, multi), "");
        std::stringstream stream(saved);
        std::string entry;
        while (std::getline(stream, entry, '\n')) {
            if (!entry.empty()) entries.push_back(entry);
            if (entries.size() == 4) break;
        }
        return entries;
    }

    void rememberRecentEntry(SearchMode mode, bool multi, const std::string& entry) {
        auto entries = getRecentEntries(mode, multi);
        entries.erase(std::remove(entries.begin(), entries.end(), entry), entries.end());
        entries.insert(entries.begin(), entry);
        if (entries.size() > 4) entries.resize(4);
        std::string saved;
        for (auto const& item : entries) {
            if (!saved.empty()) saved += "\n";
            saved += item;
        }
        Mod::get()->setSavedValue<std::string>(getRecentKey(mode, multi), saved);
    }

    void processSearchInput(EditorUI* editor, SearchMode mode, bool multi, const std::string& input);

    class GroupSearchDelegate : public SetTextPopupDelegate {
    public:
        EditorUI* editor = nullptr;
        SearchMode mode = SearchMode::Both;
        bool multi = false;

        void setTextPopupClosed(SetTextPopup*, gd::string text) override {
            std::string raw = text.c_str();
            const char* savedKey = multi ? "last-multi-group-ids" :
                mode == SearchMode::Members ? "last-members-group-id" :
                mode == SearchMode::Targets ? "last-triggers-group-id" :
                "last-find-all-group-id";
            Mod::get()->setSavedValue<std::string>(savedKey, raw);
            processSearchInput(editor, mode, multi, raw);
        }
    };

    GroupSearchDelegate s_groupSearchDelegate;

    class GroupIdArrowControls : public CCNode {
    public:
        static GroupIdArrowControls* create() {
            auto ret = new GroupIdArrowControls();
            if (ret && ret->init()) {
                ret->autorelease();
                return ret;
            }
            CC_SAFE_DELETE(ret);
            return nullptr;
        }

        CCTextInputNode* m_input = nullptr;

        void onDecrease(CCObject*) {
            changeBy(-1);
        }

        void onIncrease(CCObject*) {
            changeBy(1);
        }

        void changeBy(int amount) {
            if (!m_input) return;
            // An empty input starts at zero so the first increase produces ID 1.
            int value = 0;
            const auto current = m_input->getString();
            try {
                size_t used = 0;
                int parsed = std::stoi(current.c_str(), &used);
                if (used == current.size()) value = parsed;
            } catch (...) {}
            value = std::clamp(value + amount, 1, 99999);
            m_input->setString(std::to_string(value));
        }
    };

    void openNativeGroupIdInput(EditorUI* editor, SearchMode mode, bool multi) {
        if (!editor) return;
        s_activeEditor = editor;
        s_groupSearchDelegate.editor = editor;
        s_groupSearchDelegate.mode = mode;
        s_groupSearchDelegate.multi = multi;
        const char* savedKey = multi ? "last-multi-group-ids" :
            mode == SearchMode::Members ? "last-members-group-id" :
            mode == SearchMode::Targets ? "last-triggers-group-id" :
            "last-find-all-group-id";
        const auto previousInput = Mod::get()->getSavedValue<std::string>(savedKey, "");
        auto popup = SetTextPopup::create(
            previousInput,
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
        addGroupFinderInfoButton(popup,
            multi ? "Find Multiple Groups" :
            mode == SearchMode::Members ? "Find Group Members" :
            mode == SearchMode::Targets ? "Find Targeting Triggers" : "Find Group Objects",
            multi ? "Enter up to 10 group IDs to search for objects and triggers connected to those IDs." :
            mode == SearchMode::Members ? "Enter a group ID to find objects assigned to that group." :
            mode == SearchMode::Targets ? "Enter a group ID to find triggers that target that group." :
            "Enter a group ID to find its assigned objects and targeting triggers.");

        // Explicitly preserve the saved value, or keep a genuinely empty field
        // on a first use so the first increase press produces ID 1.
        if (!multi && popup->m_input)
            popup->m_input->setString(previousInput);

        // Add native sprite arrow controls beside the single-ID input.
        // Keep SetTextPopup itself so its Android keyboard handling is unchanged.
        if (!multi && popup->m_input) {
            auto leftSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
            auto rightSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
            // This frame faces left by default: flip the increment arrow only.
            if (rightSprite) rightSprite->setFlipX(true);
            if (leftSprite && rightSprite) {
                auto controls = GroupIdArrowControls::create();
                controls->m_input = popup->m_input;
                popup->addChild(controls, 20);

                auto left = CCMenuItemSpriteExtra::create(
                    leftSprite, controls, menu_selector(GroupIdArrowControls::onDecrease));
                auto right = CCMenuItemSpriteExtra::create(
                    rightSprite, controls, menu_selector(GroupIdArrowControls::onIncrease));
                auto menu = CCMenu::create(left, right, nullptr);
                if (menu) {
                    menu->setPosition({0.f, 0.f});
                    popup->addChild(menu, 21);
                    const auto inputWorld = popup->m_input->getParent()->convertToWorldSpace(
                        popup->m_input->getPosition());
                    const auto inputPos = popup->convertToNodeSpace(inputWorld);
                    const float halfWidth = popup->m_input->getContentSize().width * 0.5f;
                    left->setPosition({inputPos.x - halfWidth - 17.f, inputPos.y});
                    right->setPosition({inputPos.x + halfWidth + 17.f, inputPos.y});
                    left->setScale(0.58f);
                    right->setScale(0.58f);
                }
            }
        }
        popup->show();
    }

    void processSearchInput(EditorUI* editor, SearchMode mode, bool multi, const std::string& input) {
        std::string raw = input;
        if (!multi) {
            try {
                size_t used = 0;
                int id = std::stoi(raw, &used);
                if (used != raw.size() || id <= 0 || id > 99999)
                    throw std::invalid_argument("group id");
                s_searchMode = mode;
                rememberRecentEntry(mode, false, std::to_string(id));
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
            auto first = token.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) { invalid = true; continue; }
            auto last = token.find_last_not_of(" \t\r\n");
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
        std::string canonical;
        for (int id : values) {
            if (!canonical.empty()) canonical += ", ";
            canonical += std::to_string(id);
        }
        rememberRecentEntry(mode, true, canonical);
        showMultiSearchResults(editor, values);
    }

    class RecentGroupIdsPopup : public geode::Popup {
    protected:
        EditorUI* m_editor = nullptr;
        SearchMode m_mode = SearchMode::Both;
        bool m_multi = false;
        cocos2d::extension::CCScrollView* m_recentScroll = nullptr;
        CCNode* m_recentContainer = nullptr;
        CCMenu* m_arrowMenu = nullptr;
        float m_scrollOffset = 0.f;

        void updateScrollPosition(bool animated) {
            if (!m_recentScroll) return;
            // Move the same continuous row of buttons; derive the limit from
            // the actual scroll-view dimensions so the right edge is reachable.
            const float maxOffset = std::max(0.f,
                m_recentContainer->getContentSize().width - m_recentScroll->getViewSize().width);
            m_scrollOffset = std::clamp(m_scrollOffset, 0.f, maxOffset);
            m_recentScroll->setContentOffsetInDuration({-m_scrollOffset, 0.f},
                animated ? 0.16f : 0.f);
        }

        void refreshRecentButtons() {
            if (!m_recentContainer) return;
            m_recentContainer->removeAllChildrenWithCleanup(true);
            auto entries = getRecentEntries(m_mode, m_multi);
            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_recentContainer->addChild(menu);

            constexpr float slotSpacing = 76.f;
            for (size_t i = 0; i < 4; ++i) {
                const bool hasEntry = i < entries.size();
                std::string label = hasEntry ? entries[i] : "";
                if (label.size() > 5) label = label.substr(0, 4) + "...";
                auto sprite = ButtonSprite::create(label.c_str(), 54, true,
                    "bigFont.fnt", "GJ_button_05.png", 24.f, 0.46f);
                auto item = CCMenuItemSpriteExtra::create(
                    sprite, this, menu_selector(RecentGroupIdsPopup::onChoose));
                if (!item) continue;
                item->setTag(hasEntry ? static_cast<int>(i + 1) : -1);
                item->setEnabled(hasEntry);
                item->setPosition(38.f + slotSpacing * static_cast<float>(i), 23.f);
                menu->addChild(item);
            }
            const float maxOffset = entries.size() > 2
                ? slotSpacing * static_cast<float>(entries.size() - 2) : 0.f;
            m_scrollOffset = std::clamp(m_scrollOffset, 0.f, maxOffset);
            updateScrollPosition(false);
        }

        bool init(EditorUI* editor, SearchMode mode, bool multi) {
            if (!Popup::init(280.f, 250.f)) return false;
            m_editor = editor;
            m_mode = mode;
            m_multi = multi;
            const char* featureTitle = m_multi ? "Multi-Group" :
                m_mode == SearchMode::Members ? "Members" :
                m_mode == SearchMode::Targets ? "Triggers" : "Find All";
            this->setTitle(featureTitle);
            const char* featureInfo = m_multi
                ? "Search multiple group IDs in one search. Enter up to 10 IDs separated by commas. Group Finder checks the editor for objects assigned to those groups and triggers that reference those groups in supported target fields, then shows the matching results."
                : m_mode == SearchMode::Members
                    ? "Search for objects that are assigned to the group ID you enter. Group Finder checks each editor object’s group assignments and shows the objects that belong to that group. Triggers are included only when they are also assigned to the group."
                    : m_mode == SearchMode::Targets
                        ? "Search for triggers that target the group ID you enter. Group Finder checks supported trigger target fields, including Target, Center, Rotate, and Dynamic Center, and shows triggers that reference that group. This finds target links, not ordinary group membership."
                        : "Search for everything connected to the group ID you enter. Group Finder finds objects assigned to that group and triggers that reference it in supported target fields, then combines the matches so you can locate both types of connection in the editor.";
            addGroupFinderInfoButton(this, featureTitle, featureInfo);
            auto caption = CCLabelBMFont::create("Recently Used IDs", "goldFont.fnt");
            if (caption) {
                caption->setScale(0.56f);
                caption->setPosition(140.f, 126.f);
                m_mainLayer->addChild(caption, 5);
            }

            auto enterMenu = CCMenu::create();
            enterMenu->setPosition(140.f, 155.f);
            auto enter = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Enter ID", 104, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.56f),
                this, menu_selector(RecentGroupIdsPopup::onChoose));
            if (enter) {
                enter->setTag(0);
                enterMenu->addChild(enter);
            }
            m_mainLayer->addChild(enterMenu);

            // The scroll view clips a single four-button horizontal strip to
            // the same two-button viewing width. The arrow controls stay outside it.
            m_recentContainer = CCNode::create();
            m_recentContainer->setAnchorPoint({0.f, 0.f});
            // Set the full strip width BEFORE creating the scroll view.
            // CCScrollView reads its container dimensions during setup; changing
            // the width afterward can leave its horizontal scroll bounds stale.
            m_recentContainer->setContentSize({304.f, 46.f});
            m_recentScroll = cocos2d::extension::CCScrollView::create({152.f, 46.f}, m_recentContainer);
            if (!m_recentScroll) return false;
            m_recentScroll->setDirection(cocos2d::extension::kCCScrollViewDirectionHorizontal);
            m_recentScroll->setBounceable(false);
            m_recentScroll->setPosition({64.f, 77.f});
            m_mainLayer->addChild(m_recentScroll);
            refreshRecentButtons();

            m_arrowMenu = CCMenu::create();
            m_arrowMenu->setPosition({140.f, 100.f});
            auto leftSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
            auto rightSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
            if (leftSprite) leftSprite->setScale(0.62f);
            if (rightSprite) {
                rightSprite->setScale(0.62f);
                rightSprite->setFlipX(true);
            }
            if (leftSprite) {
                auto left = CCMenuItemSpriteExtra::create(
                    leftSprite, this, menu_selector(RecentGroupIdsPopup::onScrollLeft));
                if (left) {
                    left->setPosition(-91.f, 0.f);
                    m_arrowMenu->addChild(left);
                }
            }
            if (rightSprite) {
                auto right = CCMenuItemSpriteExtra::create(
                    rightSprite, this, menu_selector(RecentGroupIdsPopup::onScrollRight));
                if (right) {
                    right->setPosition(91.f, 0.f);
                    m_arrowMenu->addChild(right);
                }
            }
            m_mainLayer->addChild(m_arrowMenu);
            return true;
        }

        void onScrollLeft(CCObject*) {
            if (!m_recentScroll) return;
            m_scrollOffset = std::max(0.f, m_scrollOffset - 76.f);
            updateScrollPosition(true);
        }

        void onScrollRight(CCObject*) {
            if (!m_recentScroll || !m_recentContainer) return;
            const float maxOffset = std::max(0.f,
                m_recentContainer->getContentSize().width - m_recentScroll->getViewSize().width);
            m_scrollOffset = std::min(maxOffset, m_scrollOffset + 76.f);
            updateScrollPosition(true);
        }

        void onChoose(CCObject* sender) {
            auto* item = typeinfo_cast<CCMenuItem*>(sender);
            if (!item) return;
            int tag = item->getTag();
            if (tag == 0) {
                this->onClose(nullptr);
                openNativeGroupIdInput(m_editor, m_mode, m_multi);
                return;
            }
            if (tag < 1) return;
            auto entries = getRecentEntries(m_mode, m_multi);
            size_t index = static_cast<size_t>(tag - 1);
            if (index >= entries.size()) return;
            std::string selected = entries[index];
            this->onClose(nullptr);
            const char* savedKey = m_multi ? "last-multi-group-ids" :
                m_mode == SearchMode::Members ? "last-members-group-id" :
                m_mode == SearchMode::Targets ? "last-triggers-group-id" :
                "last-find-all-group-id";
            Mod::get()->setSavedValue<std::string>(savedKey, selected);
            processSearchInput(m_editor, m_mode, m_multi, selected);
        }

    public:
        static RecentGroupIdsPopup* create(EditorUI* editor, SearchMode mode, bool multi) {
            auto ret = new RecentGroupIdsPopup();
            if (ret->init(editor, mode, multi)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

    void openGroupIdInput(EditorUI* editor, SearchMode mode, bool multi) {
        if (!editor) return;
        s_activeEditor = editor;
        auto popup = RecentGroupIdsPopup::create(editor, mode, multi);
        if (popup) popup->show();
        else openNativeGroupIdInput(editor, mode, multi);
    }
    class GroupIndicatorPopup : public geode::Popup {
    protected:
        CCLabelBMFont* m_stateLabel = nullptr;
        CCMenu* m_actionMenu = nullptr;

        bool init() {
            if (!Popup::init(230.f, 145.f)) return false;
            this->setTitle("Group Indicator");
            addGroupFinderInfoButton(
                this,
                "Group Indicator",
                "Turn the group number indicators on or off. When enabled, matching objects show their group number in the editor."
            );

            m_stateLabel = CCLabelBMFont::create("", "bigFont.fnt");
            if (m_stateLabel) {
                m_stateLabel->setScale(0.62f);
                m_stateLabel->setPosition({115.f, 88.f});
                m_mainLayer->addChild(m_stateLabel);
            }

            updateState();
            return true;
        }

        void updateState() {
            const bool enabled = isGroupIndicatorEnabled();
            if (m_stateLabel) {
                m_stateLabel->setString(enabled ? "Indicator: ON" : "Indicator: OFF");
                m_stateLabel->setColor(enabled
                    ? ccColor3B{110, 235, 130}
                    : ccColor3B{245, 125, 125});
            }

            // Make the button describe the action it will perform, and use
            // matching native GD button colors for the two states.
            if (m_actionMenu) {
                m_actionMenu->removeFromParentAndCleanup(true);
                m_actionMenu = nullptr;
            }
            m_actionMenu = CCMenu::create();
            if (!m_actionMenu) return;
            m_actionMenu->setPosition({115.f, 43.f});
            auto action = CCMenuItemSpriteExtra::create(
                ButtonSprite::create(
                    enabled ? "Turn Off" : "Turn On",
                    104, true, "goldFont.fnt",
                    enabled ? "GJ_button_04.png" : "GJ_button_02.png",
                    24.f, 0.56f),
                this, menu_selector(GroupIndicatorPopup::onToggle));
            if (action) m_actionMenu->addChild(action);
            m_mainLayer->addChild(m_actionMenu);
        }

        void onToggle(CCObject*) {
            const bool enabled = !isGroupIndicatorEnabled();
            Mod::get()->setSavedValue<bool>("show-group-indicator", enabled);
            updateState();

            // Refresh the current search overlay immediately, rather than
            // waiting for another search or leaving stale labels on screen.
            if (s_activeEditor && s_activeEditor->m_editorLayer &&
                s_activeEditor->m_editorLayer->m_objectLayer) {
                showGroupLabels(s_activeEditor->m_editorLayer->m_objectLayer);
            }
        }

    public:
        static GroupIndicatorPopup* create() {
            auto ret = new GroupIndicatorPopup();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

    void openGroupIndicatorMenu() {
        auto popup = GroupIndicatorPopup::create();
        if (popup) popup->show();
        else FLAlertLayer::create("Group Indicator",
            "Could not open the indicator settings.", "OK")->show();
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
                std::array<geode::Ref<CCNode>, 6> items;

                auto makeTool = [this](const char* label, cocos2d::SEL_MenuHandler callback) -> geode::Ref<CCNode> {
                    // Keep each button compact; spacing belongs between buttons, not inside them.
                    auto sprite = ButtonSprite::create(label, 112, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.62f);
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
                items[5] = makeTool("Indicator", menu_selector(GroupFinderEditorUI::onGroupIndicator));

                if (std::any_of(items.begin(), items.end(), [](auto const& item) { return !item; }))
                    return nullptr;

                // Keep the buttons compact and add the requested space BETWEEN them.
                auto bar = alpha::editor_tabs::createEditButtonBar(items);
                if (auto* buttonMenu = typeinfo_cast<CCMenu*>(bar->getChildByID("button-menu"))) {
                    auto layout = RowLayout::create()
                        ->setGap(100.f)
                        ->setGrowCrossAxis(true)
                        ->setCrossAxisOverflow(false)
                        ->setAutoScale(false)
                        ->setAxisAlignment(AxisAlignment::Center)
                        ->setCrossAxisAlignment(AxisAlignment::End);
                    buttonMenu->setLayout(layout);
                    buttonMenu->updateLayout();
                }
                return bar;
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
    void onGroupIndicator(CCObject*) { openGroupIndicatorMenu(); }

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

