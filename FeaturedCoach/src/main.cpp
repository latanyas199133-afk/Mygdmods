#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <limits>
#include <utility>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace geode::prelude;

namespace featured_coach {
    static int g_manualStyleIndex = 0;

    std::vector<std::string> const& manualStyleOptions() {
        static std::vector<std::string> const options = {
            "AUTO DETECT", "Dark / Horror", "Glow", "Space", "Nature",
            "Tech / Cyberpunk", "Hell", "Underwater", "Boss Fight",
            "Dark + Glow", "Boss Fight + Hell", "Nature + Underwater",
            "Tech + Glow", "Space + Glow", "Hell + Glow"
        };
        return options;
    }

    std::string manualStyleName() {
        auto const& options = manualStyleOptions();
        int index = std::clamp(g_manualStyleIndex, 0, static_cast<int>(options.size()) - 1);
        return options[index];
    }

    std::string cycleManualStyle() {
        auto const& options = manualStyleOptions();
        g_manualStyleIndex = (g_manualStyleIndex + 1) % static_cast<int>(options.size());
        return manualStyleName();
    }
    struct Stats {
        int objects = 0;
        int triggers = 0;
        int groupedObjects = 0;
        int spikes = 0;
        int blocks = 0;
        int ungroupedTriggers = 0;
        int effectObjects = 0;
        int missingTargetCount = 0;
        float minX = 0.f;
        float maxX = 0.f;
        float minY = 0.f;
        float maxY = 0.f;
        std::array<int, 8> sections{};
        std::array<int, 8> sectionTriggers{};
        std::array<int, 8> sectionSpikes{};
        std::array<int, 8> sectionBlocks{};
        std::array<int, 8> sectionStandardGameplay{};
        std::array<std::set<int>, 8> sectionObjectTypes{};
        std::array<std::map<int, int>, 8> sectionBaseColorChannels{};
        std::array<std::map<int, int>, 8> sectionDetailColorChannels{};
        std::map<int, int> objectTypes;
        std::map<int, int> groups;
        std::map<int, int> triggerTypes;
        std::map<int, int> colorChannels;
        std::map<int, int> baseColorChannels;
        std::map<int, int> detailColorChannels;
        std::map<int, std::string> activeChannelColors;
        std::map<int, float> activeChannelOpacities;
        std::map<std::pair<int, int>, int> baseDetailPairs;
        std::set<int> assignedGroups;
        std::set<int> missingTargets;
        std::map<int, int> missingTargetUses;
        int coLocatedObjects = 0;
        int crowdedPositions = 0;
        int duplicateTypeObjects = 0;
        int stackedHazardPositions = 0;
        int stackedHazardObjects = 0;
        int exactDuplicatePlainBlocks = 0;
    };

    template <class Map>
    auto sortedCounts(Map const& values, bool byCount = true) {
        using Entry = std::pair<typename Map::key_type, typename Map::mapped_type>;
        std::vector<Entry> result(values.begin(), values.end());
        std::sort(result.begin(), result.end(), [byCount](auto const& a, auto const& b) {
            if (byCount && a.second != b.second) return a.second > b.second;
            return a.first < b.first;
        });
        return result;
    }


    // Use Geometry Dash's own serialized object data as the duplicate key.
    // This compares the complete saved object properties rather than a hand-picked subset.
    std::string plainBlockKey(GameObject* object, LevelEditorLayer* layer) {
        return object->getSaveString(layer);
    }

    int countSafeDuplicateBlocks(LevelEditorLayer* layer) {
        auto objects = layer ? layer->getAllObjects() : nullptr;
        if (!objects) return 0;
        std::set<std::string> seen;
        int duplicates = 0;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object || object->m_objectID != 1 || object->m_isTrigger ||
                object->m_groupCount > 0 || object->m_linkedGroup > 0) continue;
            auto key = plainBlockKey(object, layer);
            if (!seen.insert(key).second) ++duplicates;
        }
        return duplicates;
    }

    int removeSafeDuplicateBlocks(EditorUI* editor, LevelEditorLayer* layer) {
        auto objects = layer ? layer->getAllObjects() : nullptr;
        if (!editor || !objects) return 0;
        std::set<std::string> seen;
        std::vector<GameObject*> duplicates;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object || object->m_objectID != 1 || object->m_isTrigger ||
                object->m_groupCount > 0 || object->m_linkedGroup > 0) continue;
            auto key = plainBlockKey(object, layer);
            if (!seen.insert(key).second) duplicates.push_back(object);
        }
        for (auto object : duplicates) {
            // Keep the editor's standard object-removal path.
            editor->deleteObject(object, false);
        }
        return static_cast<int>(duplicates.size());
    }

    // Conservative first decoration pass: place non-colliding cloud decorations
    // above the current level bounds. Existing clouds near each planned point are
    // left alone so repeated use does not keep stacking the same accents.
    std::vector<CCPoint> skyAccentPositions(LevelEditorLayer* layer) {
        std::vector<CCPoint> positions;
        auto objects = layer ? layer->getAllObjects() : nullptr;
        if (!objects || objects->count() == 0) return positions;

        float minX = 0.f;
        float maxX = 0.f;
        float maxY = 0.f;
        bool first = true;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object || object->m_objectID == 129) continue; // Ignore our own cloud accents when calculating the level bounds.
            const float x = object->getPositionX();
            const float y = object->getPositionY();
            if (first) {
                minX = maxX = x;
                maxY = y;
                first = false;
            } else {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
        }
        if (first) return positions;

        const float width = std::max(0.f, maxX - minX);
        const float accentY = maxY + 75.f;
        std::vector<float> fractions;
        if (width < 180.f) fractions = {0.5f};
        else if (width < 360.f) fractions = {0.33f, 0.67f};
        else fractions = {0.2f, 0.5f, 0.8f};
        for (size_t index = 0; index < fractions.size(); ++index) {
            // Stagger the accents vertically to avoid a rigid, ruler-straight row.
            const float heightOffsets[] = {0.f, 28.f, 12.f};
            CCPoint candidate{
                minX + width * fractions[index],
                accentY + heightOffsets[index % 3]
            };
            bool cloudNearby = false;
            for (unsigned int i = 0; i < objects->count(); ++i) {
                auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
                if (!object || object->m_objectID != 129) continue; // Medium Cloud decoration
                const float dx = object->getPositionX() - candidate.x;
                const float dy = object->getPositionY() - candidate.y;
                if (dx * dx + dy * dy < 55.f * 55.f) {
                    cloudNearby = true;
                    break;
                }
            }
            if (!cloudNearby) positions.push_back(candidate);
        }
        return positions;
    }

    int addSkyAccents(LevelEditorLayer* layer) {
        if (!layer) return 0;
        auto positions = skyAccentPositions(layer);
        int added = 0;
        for (auto const& position : positions) {
            // noUndo=false asks Geometry Dash to record the normal editor undo action.
            if (layer->createObject(129, position, false)) ++added;
        }
        return added;
    }


    Stats analyze(LevelEditorLayer* layer) {
        Stats s;
        auto objects = layer ? layer->getAllObjects() : nullptr;
        if (!objects) return s;

        bool first = true;
        std::map<std::pair<int, int>, int> positionBuckets;
        std::map<std::tuple<int, int, int>, int> sameTypePositionBuckets;
        std::set<std::string> exactPlainBlockKeys;
        std::map<std::pair<int, int>, int> gameplayPositionBuckets;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;

            ++s.objects;
            ++s.objectTypes[object->m_objectID];
            if (object->m_objectID == 8) ++s.spikes;
            if (object->m_objectID == 1) {
                ++s.blocks;
                if (!object->m_isTrigger && object->m_groupCount == 0 && object->m_linkedGroup == 0) {
                    auto key = plainBlockKey(object, layer);
                    if (!exactPlainBlockKeys.insert(key).second) ++s.exactDuplicatePlainBlocks;
                }
            }
            if (object->m_targetColor > 0) ++s.colorChannels[object->m_targetColor];
            // GameObject's 2.2081 bindings expose base/detail GJSpriteColor
            // records, whose color IDs identify the palette channels used.
            if (object->m_baseColor && object->m_baseColor->m_colorID > 0) {
                ++s.baseColorChannels[object->m_baseColor->m_colorID];
            }
            if (object->m_detailColor && object->m_detailColor->m_colorID > 0) {
                ++s.detailColorChannels[object->m_detailColor->m_colorID];
            }
            if (object->m_baseColor && object->m_detailColor &&
                object->m_baseColor->m_colorID > 0 && object->m_detailColor->m_colorID > 0) {
                ++s.baseDetailPairs[{object->m_baseColor->m_colorID, object->m_detailColor->m_colorID}];
            }

            float x = object->getPositionX();
            float y = object->getPositionY();
            auto positionKey = std::make_pair(static_cast<int>(std::round(x / 2.f)), static_cast<int>(std::round(y / 2.f)));
            ++positionBuckets[positionKey];
            ++sameTypePositionBuckets[{positionKey.first, positionKey.second, object->m_objectID}];
            if (object->m_objectID == 1 || object->m_objectID == 8) {
                ++gameplayPositionBuckets[positionKey];
            }
            if (first) {
                s.minX = s.maxX = x;
                s.minY = s.maxY = y;
                first = false;
            } else {
                s.minX = std::min(s.minX, x);
                s.maxX = std::max(s.maxX, x);
                s.minY = std::min(s.minY, y);
                s.maxY = std::max(s.maxY, y);
            }

            if (object->m_groups && object->m_groupCount > 0) {
                ++s.groupedObjects;
                for (int g = 0; g < object->m_groupCount; ++g) {
                    int id = (*object->m_groups)[g];
                    if (id > 0) {
                        ++s.groups[id];
                        s.assignedGroups.insert(id);
                    }
                }
            }

            if (object->m_isTrigger) {
                ++s.triggers;
                if (!object->m_groups || object->m_groupCount == 0) ++s.ungroupedTriggers;
            }

            if (auto effect = typeinfo_cast<EffectGameObject*>(object)) {
                ++s.effectObjects;
                ++s.triggerTypes[object->m_objectID];
                int target = effect->m_targetGroupID;
                if (target > 0 && !s.assignedGroups.count(target)) {
                    // Finalized after all object group assignments are collected.
                }
            }
        }

        float width = std::max(1.f, s.maxX - s.minX);
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;
            int section = static_cast<int>(std::clamp(
                (object->getPositionX() - s.minX) / width * 8.f, 0.f, 7.f
            ));
            ++s.sections[static_cast<size_t>(section)];
            s.sectionObjectTypes[static_cast<size_t>(section)].insert(object->m_objectID);
            if (object->m_isTrigger) ++s.sectionTriggers[static_cast<size_t>(section)];
            if (object->m_objectID == 8) ++s.sectionSpikes[static_cast<size_t>(section)];
            if (object->m_objectID == 1) ++s.sectionBlocks[static_cast<size_t>(section)];
            if (object->m_objectID == 1 || object->m_objectID == 8) ++s.sectionStandardGameplay[static_cast<size_t>(section)];
            if (object->m_baseColor && object->m_baseColor->m_colorID > 0) {
                ++s.sectionBaseColorChannels[static_cast<size_t>(section)][object->m_baseColor->m_colorID];
            }
            if (object->m_detailColor && object->m_detailColor->m_colorID > 0) {
                ++s.sectionDetailColorChannels[static_cast<size_t>(section)][object->m_detailColor->m_colorID];
            }
        }

        // Check trigger targets only after the complete set of assigned groups is known.
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto effect = typeinfo_cast<EffectGameObject*>(objects->objectAtIndex(i));
            if (!effect) continue;
            int target = effect->m_targetGroupID;
            if (target > 0 && !s.assignedGroups.count(target)) {
                s.missingTargets.insert(target);
                ++s.missingTargetUses[target];
            }
        }
        s.missingTargetCount = static_cast<int>(s.missingTargets.size());
        for (auto const& entry : positionBuckets) {
            int count = entry.second;
            if (count > 1) {
                s.coLocatedObjects += count - 1;
                ++s.crowdedPositions;
            }
        }
        for (auto const& entry : sameTypePositionBuckets) {
            if (entry.second > 1) s.duplicateTypeObjects += entry.second - 1;
        }
        for (auto const& entry : gameplayPositionBuckets) {
            if (entry.second > 1) {
                ++s.stackedHazardPositions;
                s.stackedHazardObjects += entry.second - 1;
            }
        }
        // Snapshot the editor's currently resolved color values for referenced channels.
        // Trigger-driven/animated color changes may differ during actual gameplay.
        if (layer->m_effectManager) {
            std::set<int> referencedChannels;
            for (auto const& entry : s.colorChannels) referencedChannels.insert(entry.first);
            for (auto const& entry : s.baseColorChannels) referencedChannels.insert(entry.first);
            for (auto const& entry : s.detailColorChannels) referencedChannels.insert(entry.first);
            for (int channelID : referencedChannels) {
                auto color = layer->m_effectManager->activeColorForIndex(channelID);
                s.activeChannelColors[channelID] = fmt::format(
                    "#{:02X}{:02X}{:02X}",
                    static_cast<int>(color.r),
                    static_cast<int>(color.g),
                    static_cast<int>(color.b)
                );
                s.activeChannelOpacities[channelID] =
                    layer->m_effectManager->activeOpacityForIndex(channelID);
            }
        }
        return s;
    }

    void appendTopCounts(std::string& out, char const* heading,
        std::vector<std::pair<int, int>> const& counts, char const* label, int limit = 12) {
        out += fmt::format("{}\n", heading);
        if (counts.empty()) {
            out += "  None detected\n";
            return;
        }
        int shown = 0;
        for (auto const& [id, count] : counts) {
            if (shown++ >= limit) {
                out += fmt::format("  ... and {} more\n", counts.size() - limit);
                break;
            }
            out += fmt::format("  {} {}: {} object(s)\n", label, id, count);
        }
    }

    void appendActiveColorSnapshot(std::string& out, Stats const& s,
        char const* heading, std::map<int, int> const& channels) {
        out += fmt::format("{}\n", heading);
        auto counts = sortedCounts(channels);
        if (counts.empty()) {
            out += "  No referenced channels\n";
            return;
        }
        int shown = 0;
        for (auto const& [id, count] : counts) {
            if (shown++ >= 12) {
                out += fmt::format("  ... and {} more channel(s)\n", counts.size() - 12);
                break;
            }
            auto color = s.activeChannelColors.find(id);
            if (color != s.activeChannelColors.end()) {
                auto opacity = s.activeChannelOpacities.find(id);
                float opacityPct = opacity == s.activeChannelOpacities.end() ? 100.f : opacity->second * 100.f;
                out += fmt::format("  Channel {}: {} reference(s), {}, {:.0f}% opacity\n", id, count, color->second, opacityPct);
            } else {
                out += fmt::format("  Channel {}: {} reference(s), color unavailable\n", id, count);
            }
        }
    }

    std::string formatSectionChannelSamples(Stats const& s, std::map<int, int> const& channels) {
        auto counts = sortedCounts(channels);
        if (counts.empty()) return "none";
        std::string result;
        int shown = 0;
        for (auto const& [id, count] : counts) {
            if (shown >= 2) break;
            if (!result.empty()) result += ", ";
            auto color = s.activeChannelColors.find(id);
            auto opacity = s.activeChannelOpacities.find(id);
            if (color != s.activeChannelColors.end()) {
                float pct = opacity == s.activeChannelOpacities.end() ? 100.f : opacity->second * 100.f;
                result += fmt::format("{} {} ({:.0f}%)", id, color->second, pct);
            } else {
                result += fmt::format("{} (color unavailable)", id);
            }
            ++shown;
        }
        if (counts.size() > 2) result += fmt::format(", +{} more", counts.size() - 2);
        return result;
    }

    float relativeLuminance(std::string const& hex) {
        if (hex.size() != 7 || hex[0] != '#') return -1.f;
        auto linear = [](float value) {
            value /= 255.f;
            return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
        };
        try {
            float r = linear(static_cast<float>(std::stoi(hex.substr(1, 2), nullptr, 16)));
            float g = linear(static_cast<float>(std::stoi(hex.substr(3, 2), nullptr, 16)));
            float b = linear(static_cast<float>(std::stoi(hex.substr(5, 2), nullptr, 16)));
            return 0.2126f * r + 0.7152f * g + 0.0722f * b;
        } catch (...) {
            return -1.f;
        }
    }

    struct StyleSignal {
        std::string name;
        float score = 0.f;
        std::string evidence;
    };

    // First-pass style classifier from editor data. Palette signals are weighted
    // by actual channel references so one rarely-used channel cannot dominate.
    // This is deliberately conservative and is not screenshot/texture recognition.
    std::vector<StyleSignal> detectStyles(Stats const& s) {
        float dark = 0.f, bright = 0.f, blue = 0.f, green = 0.f;
        float red = 0.f, warm = 0.f, purple = 0.f, cyan = 0.f;
        float totalWeight = 0.f;

        for (auto const& [id, hex] : s.activeChannelColors) {
            if (hex.size() != 7 || hex[0] != '#') continue;
            int r = 0, g = 0, b = 0;
            try {
                r = std::stoi(hex.substr(1, 2), nullptr, 16);
                g = std::stoi(hex.substr(3, 2), nullptr, 16);
                b = std::stoi(hex.substr(5, 2), nullptr, 16);
            } catch (...) { continue; }

            int references = 0;
            if (auto it = s.colorChannels.find(id); it != s.colorChannels.end()) references += it->second;
            if (auto it = s.baseColorChannels.find(id); it != s.baseColorChannels.end()) references += it->second;
            if (auto it = s.detailColorChannels.find(id); it != s.detailColorChannels.end()) references += it->second;
            float weight = static_cast<float>(std::max(1, references));
            if (auto it = s.activeChannelOpacities.find(id); it != s.activeChannelOpacities.end()) {
                weight *= std::clamp(it->second, 0.f, 1.f);
            }
            totalWeight += weight;

            float mx = static_cast<float>(std::max({r, g, b}));
            float mn = static_cast<float>(std::min({r, g, b}));
            float brightness = mx / 255.f;
            float saturation = mx <= 0.f ? 0.f : (mx - mn) / mx;
            if (brightness < .24f) dark += weight;
            if (brightness > .72f && saturation > .45f) bright += weight;
            if (b > r * 1.18f && b > g * 1.05f) blue += weight;
            if (g > r * 1.12f && g > b * 1.08f) green += weight;
            if (r > b * 1.25f && r > g * 1.12f) red += weight;
            if (r > 145 && g > 55 && r > g * 1.12f && g > b * 1.18f) warm += weight;
            if (b > r * 1.12f && r > g * 1.08f) purple += weight;
            if (g > r * 1.05f && b > r * 1.05f && std::abs(g - b) < 100) cyan += weight;
        }

        auto pct = [totalWeight](float value) {
            return totalWeight > 0.f ? 100.f * value / totalWeight : 0.f;
        };
        float triggerRatio = s.objects > 0 ? static_cast<float>(s.triggers) / s.objects : 0.f;
        float groupedRatio = s.objects > 0 ? static_cast<float>(s.groupedObjects) / s.objects : 0.f;
        float effectRatio = s.objects > 0 ? static_cast<float>(s.effectObjects) / s.objects : 0.f;

        std::vector<StyleSignal> result;
        auto add = [&](std::string name, float score, std::string evidence) {
            result.push_back({std::move(name), std::clamp(score, 0.f, 100.f), std::move(evidence)});
        };
        add("Dark / Horror", pct(dark) * .9f,
            "share of referenced palette colors with low RGB brightness");
        add("Glow", pct(bright) * .75f + std::min(18.f, effectRatio * 25.f),
            "bright saturated referenced colors plus effect-trigger density");
        add("Space", pct(dark) * .25f + pct(blue) * .4f + pct(purple) * .35f,
            "dark, blue, and purple palette signals; no background-art recognition");
        add("Nature", pct(green) * .9f,
            "share of referenced palette colors with green-dominant RGB values");
        add("Tech / Cyberpunk", pct(cyan) * .55f + pct(purple) * .25f +
            std::min(15.f, triggerRatio * 20.f),
            "cyan/purple palette signals and trigger density");
        add("Hell", pct(red) * .55f + pct(warm) * .4f,
            "red/orange palette signals");
        add("Underwater", pct(blue) * .85f,
            "blue-dominant referenced palette colors; aquatic objects are not recognized");
        // Generic group/trigger density is weak evidence only. Custom boss art and
        // attack logic cannot reliably be inferred from these counts.
        float structural = std::min(18.f, triggerRatio * 35.f) +
            std::min(10.f, groupedRatio * 15.f) +
            std::min(12.f, effectRatio * 25.f);
        add("Possible Boss Fight", structural,
            "weak structural hint from triggers, groups, and effects—not boss detection");

        std::sort(result.begin(), result.end(), [](auto const& a, auto const& b) {
            return a.score > b.score;
        });
        return result;
    }

    // Nature-only decoration pass: place a small number of cloud accents above
    // populated level sections, rather than distributing them at fixed global fractions.
    bool natureStyleIsSelected(Stats const& stats) {
        if (g_manualStyleIndex != 0) return g_manualStyleIndex == 4;
        auto styles = detectStyles(stats);
        return !styles.empty() && styles.front().name == "Nature" &&
            styles.front().score >= 18.f;
    }

    std::vector<CCPoint> natureAccentPositions(LevelEditorLayer* layer, Stats const& stats) {
        std::vector<CCPoint> positions;
        auto objects = layer ? layer->getAllObjects() : nullptr;
        if (!objects || objects->count() == 0 || !natureStyleIsSelected(stats)) return positions;
        float width = std::max(1.f, stats.maxX - stats.minX);
        float sectionWidth = width / 8.f;
        std::array<float, 8> sectionTopY;
        sectionTopY.fill(stats.minY);
        std::array<bool, 8> hasSectionObject{};
        // Anchor each accent to the local section height instead of the level-wide
        // maximum, so a tall structure in one segment does not leave every cloud
        // floating far above unrelated, lower sections.
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;
            int section = static_cast<int>(std::clamp(
                (object->getPositionX() - stats.minX) / width * 8.f, 0.f, 7.f
            ));
            size_t index = static_cast<size_t>(section);
            sectionTopY[index] = hasSectionObject[index]
                ? std::max(sectionTopY[index], object->getPositionY())
                : object->getPositionY();
            hasSectionObject[index] = true;
        }
        for (size_t section = 0; section < stats.sections.size() && positions.size() < 4; ++section) {
            if (stats.sections[section] < 6 || !hasSectionObject[section]) continue;
            CCPoint candidate{
                stats.minX + sectionWidth * (static_cast<float>(section) + .5f),
                sectionTopY[section] + 75.f + ((section % 2) ? 18.f : 0.f)
            };
            bool cloudNearby = false;
            for (unsigned int i = 0; i < objects->count(); ++i) {
                auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
                if (!object || object->m_objectID != 129) continue;
                float dx = object->getPositionX() - candidate.x;
                float dy = object->getPositionY() - candidate.y;
                if (dx * dx + dy * dy < 55.f * 55.f) {
                    cloudNearby = true;
                    break;
                }
            }
            if (!cloudNearby) positions.push_back(candidate);
        }
        return positions;
    }

    int addNatureAccents(LevelEditorLayer* layer, Stats const& stats) {
        if (!layer) return 0;
        auto positions = natureAccentPositions(layer, stats);
        int added = 0;
        for (auto const& position : positions) {
            if (layer->createObject(129, position, false)) ++added;
        }
        return added;
    }

    struct BuildObject {
        int objectID;
        CCPoint position;
    };

    // A gameplay phrase is the designer's unit of composition and revision.
    // Its column range lets later reviews reason about the complete phrase
    // rather than treating every placed object as an unrelated decision.
    struct GameplayPhrase {
        int featureType = -1;
        int sectionIndex = -1;
        int startBlock = 0;
        int endBlock = 0; // exclusive
        int spacingAfter = 0;
        std::string sectionIntent;
    };

    struct BuildComposition {
        std::vector<BuildObject> objects;
        std::vector<GameplayPhrase> phrases;
    };

    // The designer builds one section-directed composition from gameplay
    // phrases. Structural checks remain separate from actual physics testing.
    bool editorIsEmptyForAutoBuild(LevelEditorLayer* layer) {
        auto objects = layer ? layer->getAllObjects() : nullptr;
        if (!objects) return false;
        for (unsigned int i = 0; i < objects->count(); ++i) {
            auto object = typeinfo_cast<GameObject*>(objects->objectAtIndex(i));
            if (!object) continue;
            // A normal editor start-position marker is allowed; all other placed
            // objects must be absent so the generated lane cannot overwrite work.
            if (object->m_objectID != 31) return false;
        }
        return true;
    }

    // Compose one level in a forward pass and retain explicit phrase records
    // so later review can revise coherent gameplay units.
    BuildComposition composeLevelDesign(std::mt19937& rng) {
        BuildComposition composition;
        auto& plan = composition.objects;
        constexpr int length = 112;
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        constexpr float groundY = 15.f;

        std::uniform_int_distribution<int> segmentLength(8, 14);
        std::uniform_int_distribution<int> feature(0, 5);
        std::uniform_int_distribution<int> decoration(0, 3);
        // Shape choices are rolled independently for each generated feature.
        // This varies geometry without introducing unverified object IDs.
        // Six geometry silhouettes give the reviewer more than flat or peaked
        // choices while keeping every formation on the editor's 30-unit grid.
        std::uniform_int_distribution<int> shapeVariant(0, 5);
        std::uniform_int_distribution<int> mixedOffset(2, 4);
        std::uniform_int_distribution<int> platformLength(2, 4);
        std::uniform_int_distribution<int> platformHeight(2, 4);

        for (int block = 0; block < length; ++block) {
            float x = startX + static_cast<float>(block) * grid;
            plan.push_back({1, {x, groundY}});
        }

        // A section brief records the creative job of each part of the level.
        // These briefs are the first explicit design representation; the feature
        // weights are constraints/preferences, not a pre-authored object layout.
        struct SectionBrief {
            char const* intent;
            int firstBlock;
            int endBlock;
            int minSpacing;
            int maxSpacing;
            std::array<int, 6> featureWeights;
        };
        std::array<SectionBrief, 8> sections{{
            {"introduce", 0, 14, 10, 16, {{42, 4, 18, 20, 0, 16}}},
            {"escalate", 14, 28, 8, 14, {{25, 12, 20, 16, 8, 19}}},
            {"vary", 28, 42, 8, 14, {{18, 18, 18, 16, 14, 16}}},
            {"recover", 42, 56, 10, 16, {{48, 3, 18, 18, 0, 13}}},
            {"rebuild", 56, 70, 7, 13, {{12, 20, 18, 12, 22, 16}}},
            {"contrast", 70, 84, 8, 14, {{20, 14, 22, 18, 12, 14}}},
            {"climax", 84, 98, 7, 12, {{8, 24, 16, 12, 28, 12}}},
            {"resolve", 98, 112, 10, 16, {{38, 5, 20, 20, 2, 15}}}
        }};

        // Creator profiles influence the actual gameplay rhythm, not just the
        // decorative accents. The six columns represent the six generated
        // feature families; these weights bias decisions but never prescribe
        // a fixed sequence.
        if (g_manualStyleIndex == 8 || g_manualStyleIndex == 10) {
            // Boss Fight: opening tell, first attack, recovery, rising waves,
            // second recovery, faster pressure, climax, then a clear exit.
            sections = {{
                {"introduce", 0, 14, 10, 16, {{48, 4, 18, 18, 0, 12}}},
                {"escalate", 14, 28, 8, 14, {{18, 24, 14, 10, 20, 14}}},
                {"recover", 28, 42, 10, 16, {{52, 3, 18, 17, 0, 10}}},
                {"rebuild", 42, 56, 7, 13, {{12, 22, 16, 12, 24, 14}}},
                {"recover", 56, 70, 10, 16, {{46, 4, 18, 18, 0, 14}}},
                {"contrast", 70, 84, 8, 14, {{10, 20, 18, 12, 26, 14}}},
                {"climax", 84, 98, 7, 12, {{5, 28, 15, 10, 30, 12}}},
                {"resolve", 98, 112, 10, 16, {{55, 3, 18, 16, 0, 8}}}
            }};
        } else if (g_manualStyleIndex == 1 || g_manualStyleIndex == 6 || g_manualStyleIndex == 9 || g_manualStyleIndex == 14) {
            // Dark/Hell: deliberate tension, compact pressure bursts, pauses.
            sections = {{
                {"introduce", 0, 14, 10, 16, {{50, 3, 18, 18, 0, 11}}},
                {"escalate", 14, 28, 8, 14, {{20, 18, 18, 14, 12, 18}}},
                {"vary", 28, 42, 8, 14, {{12, 22, 18, 12, 20, 16}}},
                {"recover", 42, 56, 10, 16, {{48, 3, 18, 18, 0, 13}}},
                {"rebuild", 56, 70, 7, 13, {{12, 22, 18, 12, 20, 16}}},
                {"contrast", 70, 84, 8, 14, {{18, 18, 18, 14, 16, 16}}},
                {"climax", 84, 98, 7, 12, {{7, 26, 16, 10, 27, 14}}},
                {"resolve", 98, 112, 10, 16, {{52, 3, 18, 17, 0, 10}}}
            }};
        } else if (g_manualStyleIndex == 4 || g_manualStyleIndex == 7 || g_manualStyleIndex == 11) {
            // Nature/Underwater: more breathing room and fewer dense bursts.
            for (auto& section : sections) {
                auto& weights = section.featureWeights;
                weights[0] += 10;
                weights[1] = std::max(2, weights[1] - 3);
                weights[4] = std::max(0, weights[4] - 5);
                weights[5] += 2;
            }
        } else if (g_manualStyleIndex == 5 || g_manualStyleIndex == 2 || g_manualStyleIndex == 12 || g_manualStyleIndex == 13) {
            // Tech/Glow: more frequent changes of feature type and momentum.
            for (size_t section = 1; section < 7; ++section) {
                sections[section].featureWeights[1] += 5;
                sections[section].featureWeights[2] += 3;
                sections[section].featureWeights[4] += 4;
                sections[section].featureWeights[0] = std::max(4, sections[section].featureWeights[0] - 8);
            }
        }

        int cursor = 4;
        // Track recent gameplay families so adjacent features form a phrase
        // instead of behaving like unrelated weighted rolls.
        int previousFeature = -1;
        int previousPreviousFeature = -1;
        int previousSection = -1;
        auto isHazardFeature = [](int featureType) {
            return featureType == 0 || featureType == 1 || featureType == 4;
        };
        auto isTraversalFeature = [](int featureType) {
            return featureType == 2 || featureType == 3;
        };
        while (cursor < length - 12) {
            int section = -1;
            for (int index = 0; index < static_cast<int>(sections.size()); ++index) {
                auto const& candidate = sections[static_cast<size_t>(index)];
                if (cursor >= candidate.firstBlock && cursor < candidate.endBlock) {
                    section = index;
                    break;
                }
            }
            if (section < 0) break;
            auto const& brief = sections[static_cast<size_t>(section)];
            // Keep each authored feature inside its section. The widest current
            // feature occupies five columns (mixed hazard + raised platform), so
            // leave a short, clear ground-only transition when less room remains.
            if (brief.endBlock - cursor < 5) {
                cursor = brief.endBlock;
                continue;
            }
            auto adaptiveWeights = brief.featureWeights;
            const bool enteringSection = section != previousSection;
            if (previousFeature >= 0) {
                // Strongly discourage an immediate exact repeat, while keeping
                // every feature available when the section brief requires it.
                adaptiveWeights[static_cast<size_t>(previousFeature)] =
                    std::max(1, adaptiveWeights[static_cast<size_t>(previousFeature)] / 5);

                // After a hazard, favor a traversal feature; after traversal,
                // favor a hazard. Mixed features remain a bridge between them.
                if (isHazardFeature(previousFeature)) {
                    adaptiveWeights[2] += 10;
                    adaptiveWeights[3] += 8;
                    adaptiveWeights[5] += 4;
                } else if (isTraversalFeature(previousFeature)) {
                    adaptiveWeights[0] += 7;
                    adaptiveWeights[1] += 5;
                    adaptiveWeights[4] += 5;
                    adaptiveWeights[5] += 3;
                }

                // Avoid three consecutive features from the same broad family.
                if (previousPreviousFeature >= 0 &&
                    ((isHazardFeature(previousFeature) && isHazardFeature(previousPreviousFeature)) ||
                     (isTraversalFeature(previousFeature) && isTraversalFeature(previousPreviousFeature)))) {
                    for (int candidate = 0; candidate < static_cast<int>(adaptiveWeights.size()); ++candidate) {
                        bool sameFamily = isHazardFeature(candidate) == isHazardFeature(previousFeature) &&
                            isTraversalFeature(candidate) == isTraversalFeature(previousFeature);
                        if (sameFamily) {
                            adaptiveWeights[static_cast<size_t>(candidate)] =
                                std::max(1, adaptiveWeights[static_cast<size_t>(candidate)] / 3);
                        }
                    }
                }
            }

            // At a section boundary, deliberately carry the previous section's
            // ending rhythm into the new section's opening decision. The intent
            // adjusts the bridge rather than prescribing a fixed feature layout.
            if (enteringSection && previousFeature >= 0) {
                if (brief.intent == std::string("escalate") ||
                    brief.intent == std::string("climax") ||
                    brief.intent == std::string("rebuild")) {
                    if (isHazardFeature(previousFeature)) {
                        adaptiveWeights[2] += 12;
                        adaptiveWeights[3] += 10;
                        adaptiveWeights[5] += 6;
                    } else {
                        adaptiveWeights[0] += 9;
                        adaptiveWeights[1] += 7;
                        adaptiveWeights[4] += 6;
                    }
                } else if (brief.intent == std::string("recover") ||
                    brief.intent == std::string("resolve")) {
                    adaptiveWeights[2] += 12;
                    adaptiveWeights[3] += 10;
                    adaptiveWeights[5] += 5;
                } else if (brief.intent == std::string("vary") ||
                    brief.intent == std::string("contrast")) {
                    adaptiveWeights[5] += 10;
                    if (isHazardFeature(previousFeature)) {
                        adaptiveWeights[2] += 8;
                        adaptiveWeights[3] += 6;
                    } else {
                        adaptiveWeights[0] += 6;
                        adaptiveWeights[1] += 5;
                        adaptiveWeights[4] += 4;
                    }
                }
            }
            std::discrete_distribution<int> chooseFeature(
                adaptiveWeights.begin(), adaptiveWeights.end()
            );
            int type = chooseFeature(rng);
            previousPreviousFeature = previousFeature;
            previousFeature = type;
            previousSection = section;
            int spacing = segmentLength(rng);
            spacing = std::clamp(spacing, brief.minSpacing, brief.maxSpacing);
            // Busy sections receive slightly more breathing room after a
            // double hazard; recovery sections intentionally spread features.
            if (brief.intent == std::string("introduce") ||
                brief.intent == std::string("recover") ||
                brief.intent == std::string("resolve")) spacing += 2;
            if (brief.intent == std::string("climax")) spacing = std::max(7, spacing - 1);
            float x = startX + static_cast<float>(cursor) * grid;
            const int phraseStartBlock = cursor;
            const size_t phraseObjectStart = plan.size();
            if (type == 0 || type == 1) {
                plan.push_back({8, {x, groundY + grid}});
                if (type == 1 && cursor + 1 < length - 5) {
                    plan.push_back({8, {x + grid, groundY + grid}});
                    spacing = std::max(spacing, 11);
                }
            } else if (type == 2) {
                int variant = shapeVariant(rng);
                if (variant == 0) {
                    plan.push_back({1, {x, groundY + grid}});
                    plan.push_back({1, {x + grid, groundY + grid * 2.f}});
                    plan.push_back({1, {x + grid * 2.f, groundY + grid}});
                } else if (variant == 1) {
                    plan.push_back({1, {x, groundY + grid}});
                    plan.push_back({1, {x + grid, groundY + grid}});
                    plan.push_back({1, {x + grid * 2.f, groundY + grid * 2.f}});
                    plan.push_back({1, {x + grid * 3.f, groundY + grid}});
                    spacing = std::max(spacing, 10);
                } else if (variant == 2) {
                    plan.push_back({1, {x, groundY + grid * 2.f}});
                    plan.push_back({1, {x + grid, groundY + grid}});
                    plan.push_back({1, {x + grid * 2.f, groundY + grid * 2.f}});
                } else if (variant == 3) {
                    // Ascending staircase.
                    plan.push_back({1, {x, groundY + grid}});
                    plan.push_back({1, {x + grid, groundY + grid * 2.f}});
                    plan.push_back({1, {x + grid * 2.f, groundY + grid * 3.f}});
                    spacing = std::max(spacing, 10);
                } else if (variant == 4) {
                    // Descending staircase.
                    plan.push_back({1, {x, groundY + grid * 3.f}});
                    plan.push_back({1, {x + grid, groundY + grid * 2.f}});
                    plan.push_back({1, {x + grid * 2.f, groundY + grid}});
                    spacing = std::max(spacing, 10);
                } else {
                    // A raised arch with a short, level crest.
                    plan.push_back({1, {x, groundY + grid}});
                    plan.push_back({1, {x + grid, groundY + grid * 2.f}});
                    plan.push_back({1, {x + grid * 2.f, groundY + grid * 2.f}});
                    plan.push_back({1, {x + grid * 3.f, groundY + grid}});
                    spacing = std::max(spacing, 11);
                }
            } else if (type == 3) {
                int height = platformHeight(rng);
                int width = platformLength(rng);
                for (int step = 0; step < width; ++step) {
                    plan.push_back({1, {x + static_cast<float>(step) * grid,
                        groundY + grid * static_cast<float>(height)}});
                }
                spacing = std::max(spacing, width + 6);
            } else if (type == 4) {
                plan.push_back({8, {x, groundY + grid}});
                plan.push_back({8, {x + grid, groundY + grid}});
                spacing = std::max(spacing, 13);
            } else {
                int offset = mixedOffset(rng);
                int height = platformHeight(rng);
                plan.push_back({8, {x, groundY + grid}});
                plan.push_back({1, {x + grid * static_cast<float>(offset),
                    groundY + grid * static_cast<float>(height)}});
                spacing = std::max(spacing, offset + 6);
            }
            // Record the full footprint of this selected phrase. The range is
            // derived from its actual objects, not guessed from its feature ID.
            int phraseEndBlock = phraseStartBlock + 1;
            for (size_t objectIndex = phraseObjectStart; objectIndex < plan.size(); ++objectIndex) {
                int objectBlock = static_cast<int>(std::round(
                    (plan[objectIndex].position.x - startX) / grid
                ));
                phraseEndBlock = std::max(phraseEndBlock, objectBlock + 1);
            }
            composition.phrases.push_back({
                type, section, phraseStartBlock, phraseEndBlock, spacing, brief.intent
            });

            // Advance only to this section's boundary; never skip the next brief.
            cursor = std::min(cursor + spacing, brief.endBlock);
        }

        return composition;
    }

    // Structural sanity checks run before heuristic scoring. These checks
    // catch malformed coordinates, unsupported placements, duplicate objects,
    // overlapping hazards/raised structures, and oversized adjacent spike runs.
    // They are not a substitute for Geometry Dash hitbox or jump simulation.
    bool isAutoBuildPlanStructurallyValid(std::vector<BuildObject> const& plan) {
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        std::set<std::tuple<int, int, int>> seen;
        std::set<int> hazardColumns;
        std::set<int> raisedColumns;
        std::vector<int> hazards;
        for (auto const& item : plan) {
            int block = static_cast<int>(std::round((item.position.x - startX) / grid));
            if (block < 0 || block >= 112) return false;
            if (std::abs(item.position.x - (startX + static_cast<float>(block) * grid)) > 0.5f) return false;
            auto key = std::make_tuple(item.objectID,
                static_cast<int>(std::round(item.position.x * 10.f)),
                static_cast<int>(std::round(item.position.y * 10.f)));
            if (!seen.insert(key).second) return false;

            if (item.objectID == 8) {
                if (std::abs(item.position.y - 45.f) > 0.5f) return false;
                hazardColumns.insert(block);
                hazards.push_back(block);
            } else if (item.objectID == 1) {
                if (item.position.y < 14.5f) return false;
                if (item.position.y > 15.5f) raisedColumns.insert(block);
            } else if (item.objectID == 129) {
                if (item.position.y < 100.f || item.position.y > 260.f) return false;
            } else {
                return false;
            }
        }
        for (int block : hazardColumns) {
            if (raisedColumns.count(block)) return false;
        }
        std::sort(hazards.begin(), hazards.end());
        // Triple-spike groups are an intentional supported feature.
        // Reject only a dense run of four or more spikes in four consecutive
        // columns; do not accidentally invalidate a legitimate triple.
        for (size_t i = 3; i < hazards.size(); ++i) {
            if (hazards[i] - hazards[i - 3] <= 3) return false;
        }
        return true;
    }

    // Repair exact same-type placements before scoring. This is deliberately
    // conservative: it removes only identical object IDs at identical positions
    // and never guesses whether different overlapping objects are intentional.
    std::vector<BuildObject> repairAutoBuildPlan(std::vector<BuildObject> const& input) {
        std::vector<BuildObject> repaired;
        std::set<std::tuple<int, int, int>> seen;
        repaired.reserve(input.size());
        for (auto const& item : input) {
            auto key = std::make_tuple(
                item.objectID,
                static_cast<int>(std::round(item.position.x * 10.f)),
                static_cast<int>(std::round(item.position.y * 10.f))
            );
            if (seen.insert(key).second) repaired.push_back(item);
        }
        return repaired;
    }

    // Review the composed plan and revise only objectively unsafe structural
    // conflicts. This is a bounded repair pass, not a gameplay physics test.
    std::vector<BuildObject> reviseAutoBuildPlan(
        std::vector<BuildObject> plan,
        std::vector<GameplayPhrase> const& phrases
    ) {
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        for (int pass = 0; pass < 112; ++pass) {
            std::set<int> raisedColumns;
            std::vector<int> hazardColumns;
            for (auto const& item : plan) {
                int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                if (item.objectID == 1 && item.position.y > 15.5f) raisedColumns.insert(block);
                if (item.objectID == 8) hazardColumns.push_back(block);
            }
            std::sort(hazardColumns.begin(), hazardColumns.end());

            int columnToRevise = -1;
            for (int hazard : hazardColumns) {
                if (raisedColumns.count(hazard)) {
                    columnToRevise = hazard;
                    break;
                }
            }
            if (columnToRevise < 0) {
                for (size_t i = 3; i < hazardColumns.size(); ++i) {
                    if (hazardColumns[i] - hazardColumns[i - 3] <= 3) {
                        columnToRevise = hazardColumns[i - 1];
                        break;
                    }
                }
            }
            if (columnToRevise < 0) break;

            auto hazard = std::find_if(plan.begin(), plan.end(), [&](BuildObject const& item) {
                int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                return item.objectID == 8 && block == columnToRevise;
            });
            if (hazard == plan.end()) break;
            plan.erase(hazard);
        }

        // Section pacing review: cap excessive hazard-column density so one
        // short section cannot become a continuous spike wall. Remove the
        // most tightly clustered interior hazard first, then reassess.
        for (int section = 0; section < 8; ++section) {
            int sectionStart = section * 14;
            int sectionEnd = sectionStart + 14;
            for (int pass = 0; pass < 14; ++pass) {
                std::vector<int> sectionHazards;
                for (auto const& item : plan) {
                    if (item.objectID != 8) continue;
                    int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                    if (block >= sectionStart && block < sectionEnd) sectionHazards.push_back(block);
                }
                std::sort(sectionHazards.begin(), sectionHazards.end());
                sectionHazards.erase(std::unique(sectionHazards.begin(), sectionHazards.end()), sectionHazards.end());
                if (sectionHazards.size() <= 5) break;

                int removeColumn = sectionHazards[sectionHazards.size() / 2];
                int tightestGap = std::numeric_limits<int>::max();
                for (size_t i = 1; i + 1 < sectionHazards.size(); ++i) {
                    int gap = std::min(sectionHazards[i] - sectionHazards[i - 1],
                        sectionHazards[i + 1] - sectionHazards[i]);
                    if (gap < tightestGap) {
                        tightestGap = gap;
                        removeColumn = sectionHazards[i];
                    }
                }
                plan.erase(std::remove_if(plan.begin(), plan.end(), [&](BuildObject const& item) {
                    int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                    return item.objectID == 8 && block == removeColumn;
                }), plan.end());
            }
        }

        // Phrase-level difficulty-contour review: recovery and resolution
        // should contain fewer hazard-bearing phrases than the preceding section.
        // Instead of deleting a phrase, redesign its footprint as a traversal
        // platform. This changes the gameplay idea while preserving section flow.
        auto hazardBearingPhrase = [](GameplayPhrase const& phrase) {
            return phrase.featureType == 0 || phrase.featureType == 1 ||
                phrase.featureType == 4 || phrase.featureType == 5;
        };
        std::vector<GameplayPhrase> revisedPhrases = phrases;
        // Use the section's declared creative intent rather than fixed numeric
        // positions. Creator profiles can move recovery beats to different
        // sections, so the review must follow the design brief itself.
        std::set<int> recoverySections;
        for (auto const& phrase : revisedPhrases) {
            if (phrase.sectionIntent == "recover" || phrase.sectionIntent == "resolve") {
                recoverySections.insert(phrase.sectionIndex);
            }
        }
        for (int recoverySection : recoverySections) {
            const int precedingSection = recoverySection - 1;
            std::vector<size_t> precedingPhrases;
            std::vector<size_t> recoveryPhrases;
            for (size_t index = 0; index < revisedPhrases.size(); ++index) {
                auto const& phrase = revisedPhrases[index];
                if (!hazardBearingPhrase(phrase)) continue;
                if (phrase.sectionIndex == precedingSection) precedingPhrases.push_back(index);
                if (phrase.sectionIndex == recoverySection) recoveryPhrases.push_back(index);
            }
            const size_t targetCount = precedingPhrases.empty() ? 0 : precedingPhrases.size() - 1;
            while (recoveryPhrases.size() > targetCount) {
                // Prefer the smallest footprint so the revision preserves the
                // larger designed phrases and leaves the section's pacing intact.
                auto selected = std::min_element(
                    recoveryPhrases.begin(), recoveryPhrases.end(),
                    [&](size_t a, size_t b) {
                        return (revisedPhrases[a].endBlock - revisedPhrases[a].startBlock) <
                            (revisedPhrases[b].endBlock - revisedPhrases[b].startBlock);
                    }
                );
                if (selected == recoveryPhrases.end()) break;
                auto& phrase = revisedPhrases[*selected];
                const int firstBlock = phrase.startBlock;
                const int lastBlock = phrase.endBlock;
                plan.erase(std::remove_if(plan.begin(), plan.end(), [&](BuildObject const& item) {
                    if (item.objectID != 8 && item.position.y <= 15.5f) return false;
                    int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                    return block >= firstBlock && block < lastBlock &&
                        (item.objectID == 8 || item.position.y > 15.5f);
                }), plan.end());

                // Recompose the phrase as a traversal idea chosen from its
                // neighboring feature families. The replacement stays inside
                // the original spacing reservation and recovery-section bounds.
                const int sectionEnd = (recoverySection + 1) * 14;
                const int width = std::min(3, std::max(1, phrase.spacingAfter - 2));
                const int platformEnd = std::min(sectionEnd, firstBlock + width + 1);

                int previousType = -1;
                int nextType = -1;
                int nearestPreviousEnd = std::numeric_limits<int>::min();
                int nearestNextStart = std::numeric_limits<int>::max();
                for (auto const& neighbor : revisedPhrases) {
                    if (neighbor.sectionIndex != recoverySection || &neighbor == &phrase) continue;
                    // Select the closest phrase on each side, rather than the
                    // first phrase encountered in the section's stored order.
                    if (neighbor.endBlock <= firstBlock &&
                        neighbor.endBlock > nearestPreviousEnd) {
                        nearestPreviousEnd = neighbor.endBlock;
                        previousType = neighbor.featureType;
                    }
                    if (neighbor.startBlock >= lastBlock &&
                        neighbor.startBlock < nearestNextStart) {
                        nearestNextStart = neighbor.startBlock;
                        nextType = neighbor.featureType;
                    }
                }
                // Alternate the traversal contour when adjacent phrases already
                // use raised structures, avoiding a repeated flat-platform answer.
                const bool neighboringTraversal =
                    previousType == 2 || previousType == 3 ||
                    nextType == 2 || nextType == 3;
                const int pattern = neighboringTraversal
                    ? (firstBlock + recoverySection) % 2
                    : (firstBlock + recoverySection) % 3;
                const int availableColumns = std::max(0, platformEnd - firstBlock - 1);
                for (int offset = 0; offset < availableColumns; ++offset) {
                    int height = 2;
                    if (pattern == 0) height = 2 + offset;       // ascending
                    else if (pattern == 1) height = 2 + (availableColumns - 1 - offset); // descending
                    else height = 2 + ((firstBlock + offset) % 2); // staggered platform
                    plan.push_back({1, {startX + static_cast<float>(firstBlock + 1 + offset) * grid,
                        15.f + grid * static_cast<float>(height)}});
                }
                phrase.featureType = pattern == 2 ? 3 : 2;
                phrase.endBlock = platformEnd;
                recoveryPhrases.erase(selected);
            }
        }
        // Whole-level progression review: compare hazard-bearing phrase counts
        // across adjacent sections. A non-climax section should not suddenly
        // jump more than two hazard phrases above the section before it.
        // Revise the smallest excess phrases into traversal features, preserving
        // their reserved space and leaving deliberate climax/recovery beats alone.
        std::array<int, 8> sectionHazardPhraseCounts{};
        std::array<std::string, 8> sectionIntents{};
        for (auto const& phrase : revisedPhrases) {
            if (phrase.sectionIndex < 0 || phrase.sectionIndex >= 8) continue;
            sectionIntents[static_cast<size_t>(phrase.sectionIndex)] = phrase.sectionIntent;
            if (hazardBearingPhrase(phrase)) {
                ++sectionHazardPhraseCounts[static_cast<size_t>(phrase.sectionIndex)];
            }
        }
        for (int section = 1; section < 8; ++section) {
            const auto& intent = sectionIntents[static_cast<size_t>(section)];
            if (intent.empty() || intent == "climax" || intent == "recover" || intent == "resolve") continue;
            const int allowedCount = sectionHazardPhraseCounts[static_cast<size_t>(section - 1)] + 2;
            while (sectionHazardPhraseCounts[static_cast<size_t>(section)] > allowedCount) {
                std::vector<size_t> candidates;
                for (size_t index = 0; index < revisedPhrases.size(); ++index) {
                    auto const& phrase = revisedPhrases[index];
                    if (phrase.sectionIndex == section && hazardBearingPhrase(phrase)) {
                        candidates.push_back(index);
                    }
                }
                if (candidates.empty()) break;
                const size_t selected = *std::min_element(
                    candidates.begin(), candidates.end(),
                    [&](size_t a, size_t b) {
                        return (revisedPhrases[a].endBlock - revisedPhrases[a].startBlock) <
                            (revisedPhrases[b].endBlock - revisedPhrases[b].startBlock);
                    }
                );
                auto& phrase = revisedPhrases[selected];
                const int firstBlock = phrase.startBlock;
                const int lastBlock = phrase.endBlock;
                plan.erase(std::remove_if(plan.begin(), plan.end(), [&](BuildObject const& item) {
                    const int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                    return block >= firstBlock && block < lastBlock &&
                        (item.objectID == 8 || (item.objectID == 1 && item.position.y > 15.5f));
                }), plan.end());

                const int sectionEnd = (section + 1) * 14;
                const int width = std::min(3, std::max(1, phrase.spacingAfter - 2));
                const int platformEnd = std::min(sectionEnd, firstBlock + width + 1);
                const int availableColumns = std::max(0, platformEnd - firstBlock - 1);
                const int pattern = (firstBlock + section) % 3;
                for (int offset = 0; offset < availableColumns; ++offset) {
                    int height = 2;
                    if (pattern == 0) height = 2 + offset;
                    else if (pattern == 1) height = 2 + (availableColumns - 1 - offset);
                    else height = 2 + ((firstBlock + offset) % 2);
                    plan.push_back({1, {startX + static_cast<float>(firstBlock + 1 + offset) * grid,
                        15.f + grid * static_cast<float>(height)}});
                }
                phrase.featureType = 3;
                phrase.endBlock = platformEnd;
                --sectionHazardPhraseCounts[static_cast<size_t>(section)];
            }
        }

        // Second-pass phrase review: inspect the completed sequence rather
        // than relying only on the forward-pass feature weights. If three
        // neighboring phrases in one section repeat the same broad gameplay
        // family, redesign the middle phrase as traversal to create contrast.
        auto hazardFamily = [](int type) {
            return type == 0 || type == 1 || type == 4 || type == 5;
        };
        std::vector<size_t> ordered;
        ordered.reserve(revisedPhrases.size());
        for (size_t index = 0; index < revisedPhrases.size(); ++index) {
            ordered.push_back(index);
        }
        std::stable_sort(ordered.begin(), ordered.end(), [&](size_t a, size_t b) {
            if (revisedPhrases[a].sectionIndex != revisedPhrases[b].sectionIndex)
                return revisedPhrases[a].sectionIndex < revisedPhrases[b].sectionIndex;
            return revisedPhrases[a].startBlock < revisedPhrases[b].startBlock;
        });
        std::set<size_t> redesigned;
        for (size_t index = 1; index + 1 < ordered.size(); ++index) {
            const size_t previousIndex = ordered[index - 1];
            const size_t middleIndex = ordered[index];
            const size_t nextIndex = ordered[index + 1];
            auto const& previous = revisedPhrases[previousIndex];
            auto& middle = revisedPhrases[middleIndex];
            auto const& next = revisedPhrases[nextIndex];
            if (previous.sectionIndex != middle.sectionIndex ||
                next.sectionIndex != middle.sectionIndex ||
                previous.sectionIntent == "recover" ||
                previous.sectionIntent == "resolve" ||
                middle.sectionIntent == "recover" ||
                middle.sectionIntent == "resolve" ||
                next.sectionIntent == "recover" ||
                next.sectionIntent == "resolve") continue;
            const bool repeatedHazardFamily =
                hazardFamily(previous.featureType) &&
                hazardFamily(middle.featureType) &&
                hazardFamily(next.featureType);
            const bool repeatedTraversalFamily =
                !hazardFamily(previous.featureType) &&
                !hazardFamily(middle.featureType) &&
                !hazardFamily(next.featureType);
            if ((!repeatedHazardFamily && !repeatedTraversalFamily) ||
                redesigned.count(middleIndex)) continue;

            const int firstBlock = middle.startBlock;
            const int lastBlock = middle.endBlock;
            const int sectionEnd = (middle.sectionIndex + 1) * 14;
            const int platformEnd = std::min(lastBlock, sectionEnd);
            const int availableColumns = std::max(0, platformEnd - firstBlock - 1);
            if (availableColumns < 1) continue;

            plan.erase(std::remove_if(plan.begin(), plan.end(), [&](BuildObject const& item) {
                const int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                if (block < firstBlock || block >= lastBlock) return false;
                return item.objectID == 8 || (item.objectID == 1 && item.position.y > 15.5f);
            }), plan.end());

            const int pattern = (firstBlock + middle.sectionIndex) % 3;
            for (int offset = 0; offset < availableColumns; ++offset) {
                int height = 2;
                if (pattern == 0) height = 2 + offset;
                else if (pattern == 1) height = 2 + (availableColumns - 1 - offset);
                else height = 2 + ((firstBlock + offset) % 2);
                plan.push_back({1, {startX + static_cast<float>(firstBlock + 1 + offset) * grid,
                    15.f + grid * static_cast<float>(height)}});
            }
            middle.featureType = 3;
            middle.endBlock = platformEnd;
            redesigned.insert(middleIndex);
        }

        // Geometry-aware contour review: compare the actual raised-block
        // heights in three neighboring phrases. When the outer phrases form
        // a pronounced vertical mismatch, reshape the middle traversal phrase
        // into a ramp that bridges their measured heights.
        auto phrasePeakHeight = [&](GameplayPhrase const& phrase) {
            float peak = 15.f;
            bool found = false;
            for (auto const& item : plan) {
                if (item.objectID != 1 || item.position.y <= 15.5f) continue;
                const int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                if (block < phrase.startBlock || block >= phrase.endBlock) continue;
                peak = std::max(peak, item.position.y);
                found = true;
            }
            return found ? peak : -1.f;
        };
        for (size_t index = 1; index + 1 < ordered.size(); ++index) {
            const size_t previousIndex = ordered[index - 1];
            const size_t middleIndex = ordered[index];
            const size_t nextIndex = ordered[index + 1];
            auto const& previous = revisedPhrases[previousIndex];
            auto& middle = revisedPhrases[middleIndex];
            auto const& next = revisedPhrases[nextIndex];
            if (previous.sectionIndex != middle.sectionIndex ||
                next.sectionIndex != middle.sectionIndex ||
                redesigned.count(middleIndex)) continue;

            const float previousPeak = phrasePeakHeight(previous);
            const float nextPeak = phrasePeakHeight(next);
            if (previousPeak < 0.f || nextPeak < 0.f ||
                std::abs(previousPeak - nextPeak) < 60.f) continue;

            const int firstBlock = middle.startBlock;
            const int lastBlock = middle.endBlock;
            const int platformEnd = std::min(lastBlock, (middle.sectionIndex + 1) * 14);
            const int availableColumns = std::max(0, platformEnd - firstBlock - 1);
            if (availableColumns < 2) continue;

            plan.erase(std::remove_if(plan.begin(), plan.end(), [&](BuildObject const& item) {
                const int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                return block >= firstBlock && block < lastBlock &&
                    (item.objectID == 8 || (item.objectID == 1 && item.position.y > 15.5f));
            }), plan.end());

            const float startHeight = (previousPeak - 15.f) / grid;
            const float endHeight = (nextPeak - 15.f) / grid;
            for (int offset = 0; offset < availableColumns; ++offset) {
                const float progress = static_cast<float>(offset) /
                    static_cast<float>(availableColumns - 1);
                const int height = std::clamp(
                    static_cast<int>(std::round(startHeight + (endHeight - startHeight) * progress)),
                    2, 4
                );
                plan.push_back({1, {startX + static_cast<float>(firstBlock + 1 + offset) * grid,
                    15.f + grid * static_cast<float>(height)}});
            }
            middle.featureType = 3;
            middle.endBlock = platformEnd;
            redesigned.insert(middleIndex);
        }

        // Build a lightweight route graph from elevated platform columns.
        // Each occupied platform column is a node; nearby nodes can be joined
        // when their horizontal gap and height difference satisfy conservative
        // geometric limits. Unlike phrase-pair review, this sees across empty
        // or non-platform phrases and across section boundaries. It is not a
        // physics, collision, or jump-trajectory simulation.
        std::set<int> hazardColumns;
        std::map<int, float> platformNodes;
        for (auto const& item : plan) {
            const int column = static_cast<int>(std::round((item.position.x - startX) / grid));
            if (item.objectID == 8) hazardColumns.insert(column);
            if (item.objectID == 1 && item.position.y > 15.5f) {
                auto found = platformNodes.find(column);
                if (found == platformNodes.end() || item.position.y > found->second) {
                    platformNodes[column] = item.position.y;
                }
            }
        }

        // A platform column occupied by a spike is not a safe route node.
        // Remove these columns only after collecting all hazards so object
        // ordering in the plan cannot make an unsafe platform look connected.
        for (int column : hazardColumns) {
            platformNodes.erase(column);
        }

        // Inspect consecutive route nodes in spatial order. A one- or two-column
        // gap with a modest height change can be bridged only when no spike
        // occupies the missing columns. Newly added nodes become part of the
        // graph immediately, preventing duplicate connector placement.
        for (auto current = platformNodes.begin(); current != platformNodes.end();) {
            auto next = std::next(current);
            if (next == platformNodes.end()) break;
            const int gap = next->first - current->first - 1;
            const float startHeight = current->second;
            const float endHeight = next->second;
            if (gap < 1 || gap > 2 || std::abs(startHeight - endHeight) > 60.f) {
                current = next;
                continue;
            }

            bool blocked = false;
            for (int column = current->first + 1; column < next->first; ++column) {
                if (hazardColumns.count(column)) {
                    blocked = true;
                    break;
                }
            }
            if (blocked) {
                current = next;
                continue;
            }

            const int leftColumn = current->first;
            for (int offset = 1; offset <= gap; ++offset) {
                const float progress = static_cast<float>(offset) /
                    static_cast<float>(gap + 1);
                const float interpolated = startHeight +
                    (endHeight - startHeight) * progress;
                const int height = std::clamp(
                    static_cast<int>(std::round((interpolated - 15.f) / grid)),
                    2, 4
                );
                const float y = 15.f + grid * static_cast<float>(height);
                plan.push_back({1, {startX + static_cast<float>(leftColumn + offset) * grid, y}});
                platformNodes[leftColumn + offset] = y;
            }
            // Revisit from the newly inserted node so the resulting graph is
            // checked as a continuous chain rather than a one-off patch.
            current = platformNodes.find(leftColumn + gap);
        }

        // Review the topology of the completed local graph. A lone platform
        // column can serve as an intentional stepping stone between two larger
        // route groups; when both sides have the same conservative height and
        // hazard checks, bridge only that isolated middle node's two short gaps.
        struct RouteComponent {
            int firstColumn;
            int lastColumn;
            float firstHeight;
            float lastHeight;
            size_t nodeCount;
        };
        std::vector<RouteComponent> components;
        if (!platformNodes.empty()) {
            auto componentStart = platformNodes.begin();
            auto previous = platformNodes.begin();
            for (auto node = std::next(platformNodes.begin()); node != platformNodes.end(); ++node) {
                const int gap = node->first - previous->first - 1;
                bool connected = gap <= 2 && std::abs(node->second - previous->second) <= 60.f;
                for (int column = previous->first + 1; connected && column < node->first; ++column) {
                    if (hazardColumns.count(column)) connected = false;
                }
                if (!connected) {
                    components.push_back({
                        componentStart->first, previous->first,
                        componentStart->second, previous->second,
                        static_cast<size_t>(std::distance(componentStart, std::next(previous)))
                    });
                    componentStart = node;
                }
                previous = node;
            }
            components.push_back({
                componentStart->first, previous->first,
                componentStart->second, previous->second,
                static_cast<size_t>(std::distance(componentStart, std::next(previous)))
            });
        }

        auto bridgeRouteGap = [&](int leftColumn, float leftHeight, int rightColumn, float rightHeight) {
            const int gap = rightColumn - leftColumn - 1;
            for (int offset = 1; offset <= gap; ++offset) {
                const float progress = static_cast<float>(offset) / static_cast<float>(gap + 1);
                const float interpolated = leftHeight + (rightHeight - leftHeight) * progress;
                const int height = std::clamp(
                    static_cast<int>(std::round((interpolated - 15.f) / grid)),
                    2, 4
                );
                const float y = 15.f + grid * static_cast<float>(height);
                plan.push_back({1, {startX + static_cast<float>(leftColumn + offset) * grid, y}});
                platformNodes[leftColumn + offset] = y;
            }
        };

        // A chain of one- or two-node components can be bridged only when it
        // is bounded by larger components and every adjacent gap is exactly
        // three columns, with modest height changes and no spikes. This repairs
        // a short sequence of isolated stepping stones without joining arbitrary
        // distant route groups.
        for (size_t leftIndex = 0; leftIndex + 2 < components.size(); ++leftIndex) {
            const auto& left = components[leftIndex];
            if (left.nodeCount < 2) continue;

            size_t rightIndex = leftIndex + 1;
            while (rightIndex < components.size() && components[rightIndex].nodeCount <= 2) {
                ++rightIndex;
            }
            if (rightIndex >= components.size()) continue;
            const auto& right = components[rightIndex];
            if (right.nodeCount < 2 || rightIndex == leftIndex + 1) continue;

            bool safeChain = true;
            for (size_t segment = leftIndex; segment < rightIndex; ++segment) {
                const auto& from = components[segment];
                const auto& to = components[segment + 1];
                if (to.nodeCount < 1 || to.nodeCount > 2 && segment + 1 != rightIndex) {
                    safeChain = false;
                    break;
                }
                const int gap = to.firstColumn - from.lastColumn - 1;
                if (gap != 3 || std::abs(from.lastHeight - to.firstHeight) > 60.f) {
                    safeChain = false;
                    break;
                }
                for (int column = from.lastColumn + 1; column < to.firstColumn; ++column) {
                    if (hazardColumns.count(column)) {
                        safeChain = false;
                        break;
                    }
                }
                if (!safeChain) break;
            }

            if (!safeChain) continue;
            for (size_t segment = leftIndex; segment < rightIndex; ++segment) {
                const auto& from = components[segment];
                const auto& to = components[segment + 1];
                bridgeRouteGap(from.lastColumn, from.lastHeight, to.firstColumn, to.firstHeight);
            }
            leftIndex = rightIndex - 1;
        }
        return plan;
    }

    // Compose one level design in a single forward pass. Each section's
    // design intent influences the features placed there; there is no pool of
    // competing layouts, tournament, or score-based winner selection.
    // Structural validation is retained as a safety gate, not a quality score.
    std::vector<BuildObject> makeAutoBuildPlan() {
        std::random_device source;
        std::mt19937 rng(source());
        auto composition = composeLevelDesign(rng);
        auto design = repairAutoBuildPlan(composition.objects);
        design = reviseAutoBuildPlan(std::move(design), composition.phrases);

        // Add style landmarks only after phrase review. Keeping decorative
        // objects outside the phrase-revision pass prevents a gameplay rewrite
        // from accidentally deleting a nearby visual landmark.
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        constexpr float groundY = 15.f;
        std::uniform_int_distribution<int> decoration(0, 3);
        if (g_manualStyleIndex == 4 || g_manualStyleIndex == 11) {
            for (int section = 1; section <= 4; ++section) {
                float x = startX + static_cast<float>(section * 22) * grid;
                design.push_back({129, {x, groundY + 180.f + static_cast<float>(decoration(rng)) * 12.f}});
            }
        } else {
            for (int section = 1; section <= 4; ++section) {
                float x = startX + static_cast<float>(section * 22) * grid;
                design.push_back({1, {x, groundY + grid * 3.f}});
                design.push_back({1, {x + grid, groundY + grid * 3.f}});
            }
        }

        if (!isAutoBuildPlanStructurallyValid(design)) {
            // Fail safely with a simple continuous floor rather than placing
            // malformed geometry. This fallback is not a finished level design.
            design.clear();
            design.reserve(112);
            for (int block = 0; block < 112; ++block) {
                design.push_back({1, {150.f + static_cast<float>(block) * 30.f, 15.f}});
            }
        }
        return design;
    }

    int addAutoBuild(LevelEditorLayer* layer, std::vector<BuildObject> const& plan) {
        if (!layer || !editorIsEmptyForAutoBuild(layer)) return 0;
        int added = 0;
        for (auto const& item : plan) {
            if (layer->createObject(item.objectID, item.position, false)) ++added;
        }
        return added;
    }


    void appendSectionStyleHints(std::string& out, Stats const& s) {
        out += "\nSECTION-BY-SECTION PALETTE STYLE HINTS — EXPERIMENTAL\n";
        out += "These are local color-palette hints only; they do not recognize scenery, gameplay, or visual objects.\n";
        int sectionsWithHints = 0;
        for (size_t index = 0; index < s.sections.size(); ++index) {
            Stats local;
            local.objects = s.sections[index];
            local.baseColorChannels = s.sectionBaseColorChannels[index];
            local.detailColorChannels = s.sectionDetailColorChannels[index];
            std::set<int> usedChannels;
            for (auto const& [id, count] : local.baseColorChannels) usedChannels.insert(id);
            for (auto const& [id, count] : local.detailColorChannels) usedChannels.insert(id);
            for (int id : usedChannels) {
                if (auto it = s.activeChannelColors.find(id); it != s.activeChannelColors.end()) local.activeChannelColors[id] = it->second;
                if (auto it = s.activeChannelOpacities.find(id); it != s.activeChannelOpacities.end()) local.activeChannelOpacities[id] = it->second;
            }
            auto hints = detectStyles(local);
            if (hints.empty() || hints.front().score < 12.f) {
                out += fmt::format("  Section {}: not enough local palette evidence\n", index + 1);
                continue;
            }
            ++sectionsWithHints;
            out += fmt::format("  Section {}: {} ({:.0f}/100 palette hint)", index + 1, hints.front().name, hints.front().score);
            if (hints.size() > 1 && hints[1].score >= 12.f && hints[1].score >= hints.front().score * .7f) out += fmt::format(" + {} ({:.0f})", hints[1].name, hints[1].score);
            out += "\n";
        }
        if (sectionsWithHints >= 2) out += "  Compare neighboring sections: intentional palette shifts can communicate a new area; accidental shifts may feel disconnected.\n";
        out += "  Sections without enough referenced colors are left unclassified rather than guessed.\n";
    }
    void appendStyleEngine(std::string& out, Stats const& s) {
        auto styles = detectStyles(s);
        out += "\nDETECTED LEVEL STYLE — EXPERIMENTAL\n";
        out += "Multiple styles can overlap. Scores are heuristic evidence strengths, not probabilities or visual AI recognition. Palette scores are weighted by channel usage and current opacity.\n";
        if (g_manualStyleIndex == 0) {
            out += "CREATOR STYLE OVERRIDE: AUTO DETECT (no manual preference selected)\n";
        } else {
            out += fmt::format("CREATOR STYLE OVERRIDE: {}\n", manualStyleName());
            out += "The override records the creator's intended theme; it does not prove automatic classification is correct.\n";
        }
        int shown = 0;
        for (auto const& style : styles) {
            if (style.score < 12.f || shown >= 5) continue;
            out += fmt::format("  {}: {:.0f}/100 — {}\n", style.name, style.score, style.evidence);
            ++shown;
        }
        if (shown == 0) out += "  Not enough reliable palette/structure signals yet.\n";
        out += "  Boss-fight detection is especially uncertain: custom boss art and attack logic may not be inferable from object data.\n";
        out += "  This pass cannot identify scenery, object textures, background art, or custom boss sprites. Underwater, Space, Nature, and similar tags are palette hints only.\n";
        out += "  Style-aware automatic object placement and palette editing are not implemented yet.\n";
    }

    void appendStyleCoaching(std::string& out, Stats const& s) {
        int coachingStyle = g_manualStyleIndex;
        if (coachingStyle == 0) {
            auto detected = detectStyles(s);
            static std::map<std::string, int> const styleMap = {
                {"Dark / Horror", 1}, {"Glow", 2}, {"Space", 3}, {"Nature", 4},
                {"Tech / Cyberpunk", 5}, {"Hell", 6}, {"Underwater", 7}
            };
            auto scoreFor = [&](std::string const& name) {
                auto it = std::find_if(detected.begin(), detected.end(),
                    [&](StyleSignal const& signal) { return signal.name == name; });
                return it == detected.end() ? 0.f : it->score;
            };
            float darkScore = scoreFor("Dark / Horror");
            float glowScore = scoreFor("Glow");
            float natureScore = scoreFor("Nature");
            float underwaterScore = scoreFor("Underwater");
            float techScore = scoreFor("Tech / Cyberpunk");
            float spaceScore = scoreFor("Space");
            float hellScore = scoreFor("Hell");
            auto balancedPair = [](float a, float b) {
                float strongest = std::max(a, b);
                float weakest = std::min(a, b);
                return a >= 20.f && b >= 20.f && strongest > 0.f &&
                    weakest >= strongest * .7f;
            };
            if (balancedPair(darkScore, glowScore)) {
                coachingStyle = 9;
                out += fmt::format(
                    "\nSTYLE-DIRECTED COACHING — AUTO SUGGESTION: DARK + GLOW "
                    "(Dark {:.0f}/100, Glow {:.0f}/100 heuristic signals)\n",
                    darkScore, glowScore
                );
                out += "- Both palette signals are substantial and close in strength. This is a blended suggestion, not visual recognition. Override it if it does not match your intended theme.\n";
            } else if (balancedPair(natureScore, underwaterScore)) {
                coachingStyle = 11;
                out += fmt::format(
                    "\nSTYLE-DIRECTED COACHING — AUTO SUGGESTION: NATURE + UNDERWATER "
                    "(Nature {:.0f}/100, Underwater {:.0f}/100 heuristic signals)\n",
                    natureScore, underwaterScore
                );
                out += "- Green and blue palette signals are both strong. This may indicate an organic aquatic theme, but it cannot recognize plants, water, or scenery.\n";
            } else if (balancedPair(techScore, glowScore)) {
                coachingStyle = 12;
                out += fmt::format(
                    "\nSTYLE-DIRECTED COACHING — AUTO SUGGESTION: TECH + GLOW "
                    "(Tech {:.0f}/100, Glow {:.0f}/100 heuristic signals)\n",
                    techScore, glowScore
                );
                out += "- Cyan/purple structure and bright-effect signals are both strong. This is a palette/trigger heuristic, not visual recognition.\n";
            } else if (balancedPair(spaceScore, glowScore)) {
                coachingStyle = 13;
                out += fmt::format(
                    "\nSTYLE-DIRECTED COACHING — AUTO SUGGESTION: SPACE + GLOW "
                    "(Space {:.0f}/100, Glow {:.0f}/100 heuristic signals)\n",
                    spaceScore, glowScore
                );
                out += "- Dark blue/purple palette and bright-effect signals are both strong. This suggests a luminous space theme but cannot recognize stars or scenery.\n";
            } else if (balancedPair(hellScore, glowScore)) {
                coachingStyle = 14;
                out += fmt::format(
                    "\nSTYLE-DIRECTED COACHING — AUTO SUGGESTION: HELL + GLOW "
                    "(Hell {:.0f}/100, Glow {:.0f}/100 heuristic signals)\n",
                    hellScore, glowScore
                );
                out += "- Warm red/orange palette and bright-effect signals are both strong. Treat this as a palette hint, not proof of fire or lava visuals.\n";
            } else if (!detected.empty() && detected.front().score >= 18.f) {
                auto it = styleMap.find(detected.front().name);
                if (it != styleMap.end()) {
                    coachingStyle = it->second;
                    out += fmt::format(
                        "\nSTYLE-DIRECTED COACHING — AUTO SUGGESTION: {} ({:.0f}/100 heuristic signal)\n",
                        detected.front().name, detected.front().score
                    );
                    out += "- This is a best-effort palette/structure guess, not visual recognition. Override it if it does not match your intended theme.\n";
                }
            }
        }
        if (coachingStyle == g_manualStyleIndex && g_manualStyleIndex == 0) {
            out += "\nSTYLE-DIRECTED COACHING — GENERAL\n";
        } else if (g_manualStyleIndex != 0) {
            out += "\nSTYLE-DIRECTED COACHING — CREATOR OVERRIDE\n";
        }
        switch (coachingStyle) {
            case 0:
                out += "- No style signal is strong enough to choose a specialized coaching profile. Prioritize clear gameplay silhouettes, consistent palette roles, and deliberate transitions.\n";
                out += "- Choose a creator style override if you know the intended theme; automatic tags cannot inspect scenery or custom art.\n";
                break;
            case 1:
                out += "- DARK / HORROR: preserve readable silhouettes and hazard edges against dark backgrounds; use bright accents sparingly.\n";
                out += "- Build tension with controlled contrast and intentional quiet sections; avoid making every object equally bright.\n";
                break;
            case 2:
                out += "- GLOW: reserve the strongest bright colors for focal objects and transitions; keep gameplay outlines distinct from decorative glow.\n";
                out += "- Check effects against the actual background so hazards do not disappear into overlapping light.\n";
                break;
            case 3:
                out += "- SPACE: establish depth with restrained starfields and layered distant scenery; keep the playable route visually dominant.\n";
                out += "- Use palette shifts or layered scenery to distinguish areas instead of filling every gap with stars.\n";
                break;
            case 4:
                out += "- NATURE: vary organic silhouettes and scale; avoid repeating the same plant or rock shape at identical intervals.\n";
                out += "- Keep foliage and foreground decoration clear of player paths and hazard silhouettes.\n";
                break;
            case 5:
                out += "- TECH / CYBERPUNK: use a consistent small neon palette and repeat structural motifs; avoid unrelated colors competing for attention.\n";
                out += "- Separate decorative circuitry from gameplay indicators with spacing, brightness, and shape.\n";
                break;
            case 6:
                out += "- HELL: use warm fire/lava accents as focal points, balanced by darker structural areas; avoid a uniformly red screen.\n";
                out += "- Make dangerous surfaces and safe platforms distinguishable when intense effects are active.\n";
                break;
            case 7:
                out += "- UNDERWATER: create depth with layered silhouettes and restrained blue/green variation; use bubbles or currents as accents, not visual noise.\n";
                out += "- Keep player and hazard edges readable against blue backgrounds and translucent effects.\n";
                break;
            case 8:
                out += "- BOSS FIGHT: make attack tells, safe zones, and phase changes unmistakable before increasing visual intensity.\n";
                out += "- Keep the boss readable during attacks; test each phase for fair reaction time and effects that may hide collision hazards.\n";
                out += "- Trigger/group patterns are only weak structural clues; they do not confirm that actual boss mechanics exist.\n";
                break;
            case 9:
                out += "- DARK + GLOW: use glow as a deliberate navigation and attack cue against dark negative space; keep secondary decoration subdued.\n";
                out += "- Check that glow does not wash out spike edges, platforms, or player outlines.\n";
                break;
            case 10:
                out += "- BOSS FIGHT + HELL: use warm attack telegraphs and distinct phase palettes; make each warning visually consistent and learnable.\n";
                out += "- Keep safe zones readable through fire effects and verify that each attack has fair, testable timing.\n";
                break;
            case 11:
                out += "- NATURE + UNDERWATER: combine organic silhouettes with layered aquatic depth; use green and blue as coordinated roles rather than competing full-screen washes.\n";
                out += "- Keep plants, bubbles, currents, and foreground shapes away from the playable route and hazard edges.\n";
                break;
            case 12:
                out += "- TECH + GLOW: use controlled neon circuitry and bright focal effects; reserve the highest intensity for important cues and transitions.\n";
                out += "- Separate decorative light trails from gameplay indicators and check that glow never erases hazard silhouettes.\n";
                break;
            case 13:
                out += "- SPACE + GLOW: use luminous accents to guide attention through layered depth; keep stars and distant scenery dimmer than gameplay.\n";
                out += "- Avoid bright particle fields behind hazards and preserve a clear route through the visual effects.\n";
                break;
            case 14:
                out += "- HELL + GLOW: use hot highlights for focal fire-like accents while retaining dark structural areas for contrast.\n";
                out += "- Avoid covering hazard edges with bloom; use intensity changes to support transitions rather than constant visual noise.\n";
                break;
            default:
                out += "- Review the selected theme for palette consistency, readable gameplay silhouettes, and intentional transitions.\n";
                break;
        }
    }


    std::string buildReport(Stats const& s) {
        if (s.objects == 0) {
            return "No editable level objects were found. Open your level in the editor and run the scan again.";
        }

        float triggerPct = 100.f * s.triggers / s.objects;
        float groupedPct = 100.f * s.groupedObjects / s.objects;
        int minSection = *std::min_element(s.sections.begin(), s.sections.end());
        int maxSection = *std::max_element(s.sections.begin(), s.sections.end());
        float average = static_cast<float>(s.objects) / s.sections.size();
        int denseSections = 0;
        int emptySections = 0;
        for (int count : s.sections) {
            if (count > average * 1.8f) ++denseSections;
            if (count < average * .25f) ++emptySections;
        }

        std::string out = fmt::format(
            "LEVEL SNAPSHOT\n"
            "Objects scanned: {}\n"
            "Horizontal span: {:.0f} units\n"
            "Vertical span: {:.0f} units\n"
            "Eight-section density range: {}–{} objects\n\n"
            "GAMEPLAY & STRUCTURE\n"
            "Standard blocks (ID 1): {}\n"
            "Standard spikes (ID 8): {}\n"
            "Trigger-flagged objects: {} ({:.1f}%)\n"
            "Effect trigger objects: {}\n"
            "Objects with at least one group: {} ({:.1f}%)\n"
            "Trigger-flagged objects with no group: {}\n"
            "Objects sharing near-identical positions: {} across {} locations\n"
            "Same-type duplicate candidates: {}\n"
            "Stacked block/spike candidates: {} across {} locations\n"
            "Exact duplicate plain blocks (serialized data): {}\n\n",
            s.objects, s.maxX - s.minX, s.maxY - s.minY, minSection, maxSection,
            s.blocks, s.spikes, s.triggers, triggerPct, s.effectObjects,
            s.groupedObjects, groupedPct, s.ungroupedTriggers, s.coLocatedObjects, s.crowdedPositions,
            s.duplicateTypeObjects, s.stackedHazardObjects, s.stackedHazardPositions,
            s.exactDuplicatePlainBlocks
        );

        out += "SECTION DENSITY (left to right)\n";
        for (size_t i = 0; i < s.sections.size(); ++i) {
            int bars = std::min(24, static_cast<int>(std::round(
                24.f * s.sections[i] / std::max(1, maxSection)
            )));
            out += fmt::format("  {}: {:>5}  {}\n", i + 1, s.sections[i], std::string(bars, '#'));
        }

        out += "\nSEGMENT-BY-SEGMENT REVIEW (left to right)\n";
        out += "Segment | Objects | Types | Blocks | Spikes | Triggers | Std gameplay | Review hint\n";
        for (size_t i = 0; i < s.sections.size(); ++i) {
            char const* hint = "balanced count";
            if (s.sections[i] == 0) hint = "empty in object data";
            else if (s.sections[i] > average * 1.8f) hint = "dense; inspect readability";
            else if (s.sections[i] < average * .25f) hint = "sparse; check pacing";
            else if (s.sectionTriggers[i] > s.sections[i] * .35f) hint = "trigger-heavy; test visibility";
            out += fmt::format("  {} | {} | {} | {} | {} | {} | {} | {}\n", i + 1, s.sections[i], s.sectionObjectTypes[i].size(), s.sectionBlocks[i], s.sectionSpikes[i], s.sectionTriggers[i], s.sectionStandardGameplay[i], hint);
        }
        out += "\nTRIGGER & GROUP AUDIT\n";
        out += fmt::format("Unique assigned Group IDs: {}\n", s.assignedGroups.size());
        out += fmt::format("Trigger target IDs with no matching assigned group: {}\n", s.missingTargets.size());
        if (!s.missingTargets.empty()) {
            out += "  Check these target IDs: ";
            int shown = 0;
            for (int id : s.missingTargets) {
                if (shown++ == 12) { out += "..."; break; }
                out += fmt::format("{} ({} trigger refs) ", id, s.missingTargetUses.at(id));
            }
            out += "\n";
        }

        out += "\nTRIGGER TYPE INVENTORY\n";
        appendTopCounts(out, "Effect trigger object IDs (most common first):", sortedCounts(s.triggerTypes), "ID");
        out += "\nGROUP INVENTORY\n";
        appendTopCounts(out, "Group IDs assigned to objects:", sortedCounts(s.groups, false), "Group");

        out += "\nVISUAL SYSTEMS\n";
        out += fmt::format("Non-default target-color references: {} distinct channel(s)\n", s.colorChannels.size());
        appendTopCounts(out, "Most-used target-color channels:", sortedCounts(s.colorChannels), "Channel");
        out += fmt::format("Base-color palette references: {} distinct channel(s)\n", s.baseColorChannels.size());
        appendTopCounts(out, "Most-used base-color channels:", sortedCounts(s.baseColorChannels), "Channel");
        out += fmt::format("Detail-color palette references: {} distinct channel(s)\n", s.detailColorChannels.size());
        appendTopCounts(out, "Most-used detail-color channels:", sortedCounts(s.detailColorChannels), "Channel");
        out += fmt::format("Distinct object IDs used: {}\n", s.objectTypes.size());

        out += "\nACTIVE EDITOR COLOR SNAPSHOT\n";
        out += "Resolved colors from the editor's current color state (not a gameplay-wide animation preview):\n";
        appendActiveColorSnapshot(out, s, "Target-color channel values:", s.colorChannels);
        appendActiveColorSnapshot(out, s, "Base-color channel values:", s.baseColorChannels);
        appendActiveColorSnapshot(out, s, "Detail-color channel values:", s.detailColorChannels);

        out += "\nBASE / DETAIL READABILITY REVIEW\n";
        out += "Objects using both channels are checked for raw RGB brightness separation. Opacity and background compositing are reported as caveats, not calculated into a contrast score.\n";
        if (s.baseDetailPairs.empty()) {
            out += "  No objects with both explicit base and detail channels found.\n";
        } else {
            auto pairs = sortedCounts(s.baseDetailPairs);
            int shownPairs = 0;
            for (auto const& [pair, count] : pairs) {
                if (shownPairs++ >= 10) {
                    out += fmt::format("  ... and {} more channel pair(s)\n", pairs.size() - 10);
                    break;
                }
                auto baseColor = s.activeChannelColors.find(pair.first);
                auto detailColor = s.activeChannelColors.find(pair.second);
                if (baseColor == s.activeChannelColors.end() || detailColor == s.activeChannelColors.end()) {
                    out += fmt::format("  Base {} / detail {}: {} object(s), color unavailable\n", pair.first, pair.second, count);
                    continue;
                }
                float baseLum = relativeLuminance(baseColor->second);
                float detailLum = relativeLuminance(detailColor->second);
                float difference = baseLum >= 0.f && detailLum >= 0.f ? std::abs(baseLum - detailLum) : -1.f;
                auto baseOpacityIt = s.activeChannelOpacities.find(pair.first);
                auto detailOpacityIt = s.activeChannelOpacities.find(pair.second);
                float baseOpacity = baseOpacityIt == s.activeChannelOpacities.end() ? 1.f : baseOpacityIt->second;
                float detailOpacity = detailOpacityIt == s.activeChannelOpacities.end() ? 1.f : detailOpacityIt->second;
                char const* note = difference >= 0.f && difference < 0.12f
                    ? "similar raw brightness; review detail readability"
                    : "raw brightness separation detected";
                if (baseOpacity < 0.95f || detailOpacity < 0.95f) {
                    note = "opacity below 95%; inspect against the actual background";
                }
                out += fmt::format("  Base {} {} ({:.0f}%) / detail {} {} ({:.0f}%): {} object(s), raw RGB brightness difference {:.2f} — {}\n",
                    pair.first, baseColor->second, baseOpacity * 100.f,
                    pair.second, detailColor->second, detailOpacity * 100.f, count,
                    std::max(0.f, difference), note);
            }
        }

        appendStyleEngine(out, s);
        appendSectionStyleHints(out, s);

        out += "\nPALETTE BY LEVEL SECTION\n";
        out += "Segment | Base channels | Detail channels | Palette note\n";
        int mixedPaletteSections = 0;
        int abruptPaletteTransitions = 0;
        auto sharesChannel = [](auto const& left, auto const& right) {
            for (auto const& entry : left) {
                if (right.count(entry.first) != 0) return true;
            }
            return false;
        };
        for (size_t i = 0; i < s.sections.size(); ++i) {
            auto const& base = s.sectionBaseColorChannels[i];
            auto const& detail = s.sectionDetailColorChannels[i];
            auto baseTop = sortedCounts(base);
            auto detailTop = sortedCounts(detail);
            int baseId = baseTop.empty() ? 0 : baseTop.front().first;
            int detailId = detailTop.empty() ? 0 : detailTop.front().first;
            int sharedBase = i > 0 ? static_cast<int>(std::count_if(
                base.begin(), base.end(), [&](auto const& entry) {
                    return s.sectionBaseColorChannels[i - 1].count(entry.first) != 0;
                })) : 0;
            int sharedDetail = i > 0 ? static_cast<int>(std::count_if(
                detail.begin(), detail.end(), [&](auto const& entry) {
                    return s.sectionDetailColorChannels[i - 1].count(entry.first) != 0;
                })) : 0;
            bool baseShift = i > 0 && !base.empty() && !s.sectionBaseColorChannels[i - 1].empty()
                && sharedBase == 0;
            bool detailShift = i > 0 && !detail.empty() && !s.sectionDetailColorChannels[i - 1].empty()
                && sharedDetail == 0;
            char const* note = "limited channel spread";
            if (base.size() > 4 || detail.size() > 4) {
                note = "many channels; check palette cohesion";
                ++mixedPaletteSections;
            } else if (baseShift || detailShift) {
                note = "no shared channel with previous segment; review transition";
                ++abruptPaletteTransitions;
            } else if (base.empty() && detail.empty()) {
                note = "no explicit base/detail channel refs";
            }
            out += fmt::format("  {} | {} (top {}) | {} (top {}) | shared with previous: base {}, detail {} | {}\n",
                i + 1, base.size(), baseId ? fmt::format("{}", baseId) : "-",
                detail.size(), detailId ? fmt::format("{}", detailId) : "-",
                sharedBase, sharedDetail, note);
            out += fmt::format("      Current base RGB/opacity: {} | detail RGB/opacity: {}\n",
                formatSectionChannelSamples(s, base),
                formatSectionChannelSamples(s, detail));
        }
        out += fmt::format("Adjacent sections with a base or detail channel break: {}\n", abruptPaletteTransitions);

        out += "\nMOST COMMON OBJECT TYPES\n";
        auto commonTypes = sortedCounts(s.objectTypes);
        int typeLimit = std::min(18, static_cast<int>(commonTypes.size()));
        for (int i = 0; i < typeLimit; ++i) {
            out += fmt::format("  Object ID {}: {}\n", commonTypes[i].first, commonTypes[i].second);
        }
        if (commonTypes.size() > static_cast<size_t>(typeLimit)) {
            out += fmt::format("  ... and {} less common type(s)\n", commonTypes.size() - typeLimit);
        }


        out += "\nCOACHING NOTES\n";
        appendStyleCoaching(out, s);
        if (denseSections >= 2 || emptySections >= 2) {
            out += "- Density changes noticeably between sections. Playtest transitions between busy and quiet areas; use intentional pacing rather than filling every gap.\n";
        } else {
            out += "- The horizontal object distribution is fairly consistent. Check that visual rhythm still changes intentionally with the music and gameplay.\n";
        }
        int lowVarietySections = 0;
        for (size_t i = 0; i < s.sections.size(); ++i) {
            if (s.sections[i] >= 12 && s.sectionObjectTypes[i].size() <= 2) ++lowVarietySections;
        }
        if (lowVarietySections > 0) {
            out += "- One or more object-heavy sections use only one or two object types. If these are decoration sections, consider adding deliberate shape variation; if they are gameplay sections, prioritize readability over extra detail.\n";
        }
        bool triggerHotspot = false;
        for (size_t i = 0; i < s.sections.size(); ++i) {
            if (s.sectionTriggers[i] >= 4 && s.sectionTriggers[i] > s.triggers / 3) triggerHotspot = true;
        }
        if (triggerHotspot) {
            out += "- One segment contains a large share of the level's trigger objects. Play through that segment with effects enabled and disabled to check for visual clutter or obscured hazards.\n";
        }
        int objectHeavyNoStandardGameplay = 0;
        for (size_t i = 0; i < s.sections.size(); ++i) {
            if (s.sections[i] >= 12 && s.sectionStandardGameplay[i] == 0) ++objectHeavyNoStandardGameplay;
        }
        if (objectHeavyNoStandardGameplay > 0) {
            out += "- At least one object-heavy segment contains no standard block/spike objects. If that stretch is decoration, ensure gameplay remains clear; if it contains custom hazards or platforms, review their hitboxes manually.\n";
        }
        if (s.coLocatedObjects > 0) {
            out += "- Some objects share nearly identical editor positions. This can be intentional decoration layering, but inspect these spots for accidental duplicates or stacked gameplay objects.\n";
        }
        if (s.exactDuplicatePlainBlocks > 0) {
            out += "- Exact serialized copies of ungrouped standard blocks were found. They may be accidental duplicates, but identical layering can also be intentional; inspect before using AUTO FIX DUPLICATES.\n";
        }
        bool abruptDensityChange = false;
        for (size_t i = 1; i < s.sections.size(); ++i) {
            int larger = std::max(s.sections[i - 1], s.sections[i]);
            int smaller = std::min(s.sections[i - 1], s.sections[i]);
            if (larger >= 8 && larger > smaller * 3) abruptDensityChange = true;
        }
        if (abruptDensityChange) {
            out += "- Neighboring segments have a sharp object-density change. Check the transition in play mode so the pacing change feels intentional rather than abrupt.\n";
        }
        if (s.missingTargetCount > 0) {
            out += "- Some effect triggers target Group IDs that are not assigned to any object in the scan. Verify each ID; some setups intentionally use indirect trigger chains.\n";
        } else {
            out += "- No obvious missing target-group assignments were detected by this basic audit. Test every trigger chain in play mode.\n";
        }
        if (triggerPct > 35.f) {
            out += "- Trigger share is high. Make sure effects do not hide hazards, portals, or the player's route.\n";
        } else if (s.effectObjects > 0) {
            out += "- Keep trigger effects readable: use contrast, controlled duration, and clear transitions.\n";
        }
        if (s.spikes == 0) {
            out += "- No standard spike objects (ID 8) were detected. If the level uses custom hazards, check their hitboxes and readability manually.\n";
        }
        if (groupedPct < 10.f && s.effectObjects > 0) {
            out += "- Few objects have groups despite effect triggers being present. Review whether animated objects are assigned to the intended groups.\n";
        }
        if (s.colorChannels.empty() && s.baseColorChannels.empty() && s.detailColorChannels.empty()) {
            out += "- No non-default target, base, or detail color-channel references were detected. A deliberate palette and strong gameplay contrast can help visual clarity.\n";
        } else {
            out += "- Review target, base, and detail channel reuse together; keep important gameplay objects readable against the background. Channel counts do not reveal the final rendered RGB colors.\n";
        }
        if (mixedPaletteSections > 0) {
            out += "- Some sections reference more than four distinct base or detail channels. This is not automatically a problem, but check whether those sections share a coherent palette or whether color changes are intentional.\n";
        }
        if (abruptPaletteTransitions > 0) {
            out += "- Some adjacent sections have no base or detail channel IDs in common. This may be an intentional color transition; review the boundary to make sure it feels deliberate rather than accidental.\n";
        }

        out += "\nIMPORTANT LIMITS\n";
        out += "This scan can inspect object data, positions, IDs, groups, and color-channel references. It cannot judge decoration quality, sync, gameplay fairness, originality, visual polish, or fun from object counts alone. It does not predict or guarantee a Featured rating. Playtest the level and get human feedback.";
        return out;
    }
}

static bool g_featuredCoachMenuOpen = false;
static CCLabelBMFont* g_featuredCoachMenuLabel = nullptr;
static FLAlertLayer* g_pendingCleanupAlert = nullptr;
static FLAlertLayer* g_pendingSkyAlert = nullptr;
static FLAlertLayer* g_pendingNatureAlert = nullptr;
static FLAlertLayer* g_pendingBuildAlert = nullptr;
static std::vector<featured_coach::BuildObject> g_pendingBuildPlan;

// Use Geometry Dash's native alert for informational messages. The custom
// scroll popup rendered empty on some Android layouts, so avoid that fragile
// path and let the game's own alert handle text layout and wrapping.
static void showFeaturedCoachInfo(std::string const& title, std::string const& message) {
    FLAlertLayer::create(title.c_str(), message.c_str(), "CLOSE")->show();
}

class $modify(FeaturedCoachEditorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto menu = CCMenu::create();
        // CCMenu's default anchor can vary with its content bounds. Set it
        // explicitly because all action items are positioned around x = 0.
        // CCMenu items are laid out from the menu's left edge in this overlay, so
        // reserve the full menu width before placing its origin near the right edge.
        menu->setAnchorPoint({0.5f, 0.5f});
        menu->setID("featured-coach-menu"_spr);
        menu->setZOrder(10000);

        // Keep the editor overlay compact: one always-visible launcher opens a
        // responsive action menu. The vertical spacing is derived from the
        // current viewport so the final action remains on-screen on short phones.
        auto size = CCDirector::sharedDirector()->getWinSize();
        const float menuWidth = std::max(72.f, std::min(156.f, size.width - 16.f));
        const float rowStep = std::min(29.f, std::max(17.f, (size.height - 52.f) / 7.f));
        const float tileHeight = std::max(15.f, rowStep * 0.82f);
        const float horizontalMargin = 8.f;
        const float centerX = size.width - menuWidth - horizontalMargin;
        menu->setPosition({centerX, size.height - rowStep / 2.f - 8.f});

        auto makeButton = [&](char const* title, ccColor4B color, SEL_MenuHandler callback,
                              char const* id, float y, float textScale) {
            auto tile = CCLayerColor::create(color, menuWidth, tileHeight);
            auto label = CCLabelBMFont::create(title, "bigFont.fnt");
            label->setScale(std::min(textScale, (menuWidth - 10.f) /
                std::max(1.f, label->getContentSize().width)));
            label->setPosition({menuWidth / 2.f, tileHeight / 2.f});
            tile->addChild(label);
            auto item = CCMenuItemSpriteExtra::create(tile, this, callback);
            item->setID(id);
            item->setPosition({0.f, y});
            menu->addChild(item);
            return item;
        };

        auto launcherTile = CCLayerColor::create({48, 132, 103, 245}, menuWidth, tileHeight);
        auto launcherLabel = CCLabelBMFont::create("FEATURED COACH  +", "bigFont.fnt");
        launcherLabel->setScale(std::min(.27f, (menuWidth - 10.f) /
            std::max(1.f, launcherLabel->getContentSize().width)));
        launcherLabel->setPosition({menuWidth / 2.f, tileHeight / 2.f});
        launcherTile->addChild(launcherLabel);
        auto launcher = CCMenuItemSpriteExtra::create(
            launcherTile, this, menu_selector(FeaturedCoachEditorUI::toggleFeaturedCoachMenu)
        );
        launcher->setID("featured-coach-toggle"_spr);
        launcher->setPosition({0.f, 0.f});
        menu->addChild(launcher);
        g_featuredCoachMenuLabel = launcherLabel;
        g_featuredCoachMenuOpen = false;

        auto audit = makeButton("LEVEL AUDIT", {48, 132, 103, 245},
            menu_selector(FeaturedCoachEditorUI::runFeatureCheck),
            "featured-coach-button"_spr, -rowStep, .24f);
        auto fix = makeButton("AUTO FIX DUPLICATES", {160, 105, 48, 245},
            menu_selector(FeaturedCoachEditorUI::onAutoFixDuplicates),
            "featured-coach-auto-fix"_spr, -rowStep * 2.f, .205f);
        auto sky = makeButton("ADD SKY ACCENTS", {62, 112, 156, 245},
            menu_selector(FeaturedCoachEditorUI::onAutoDecorateSky),
            "featured-coach-sky-accents"_spr, -rowStep * 3.f, .22f);
        auto style = makeButton("CHANGE LEVEL STYLE", {105, 82, 145, 245},
            menu_selector(FeaturedCoachEditorUI::onCycleStyle),
            "featured-coach-style-override"_spr, -rowStep * 4.f, .205f);
        auto nature = makeButton("NATURE ACCENTS", {76, 132, 88, 245},
            menu_selector(FeaturedCoachEditorUI::onAutoNatureDecorate),
            "featured-coach-nature-accents"_spr, -rowStep * 5.f, .22f);
        auto build = makeButton("AUTO BUILD LEVEL", {174, 91, 58, 245},
            menu_selector(FeaturedCoachEditorUI::onAutoBuild),
            "featured-coach-auto-build"_spr, -rowStep * 6.f, .22f);

        for (auto item : {audit, fix, sky, style, nature, build}) item->setVisible(false);

        this->addChild(menu, 10000);
        return true;
    }


    void toggleFeaturedCoachMenu(CCObject* sender) {
        auto toggleItem = typeinfo_cast<CCNode*>(sender);
        auto menu = toggleItem ? typeinfo_cast<CCMenu*>(toggleItem->getParent()) : nullptr;
        if (!menu) return;
        g_featuredCoachMenuOpen = !g_featuredCoachMenuOpen;
        auto children = menu->getChildren();
        for (unsigned int i = 0; children && i < children->count(); ++i) {
            auto item = typeinfo_cast<CCNode*>(children->objectAtIndex(i));
            if (item && item != sender) item->setVisible(g_featuredCoachMenuOpen);
        }
        if (g_featuredCoachMenuLabel) {
            g_featuredCoachMenuLabel->setString(
                g_featuredCoachMenuOpen ? "FEATURED COACH  -" : "FEATURED COACH  +"
            );
        }
    }

    void onCycleStyle(CCObject*) {
        auto selected = featured_coach::cycleManualStyle();
        Mod::get()->setSavedValue<int>("creator-style-index", featured_coach::g_manualStyleIndex);
        showFeaturedCoachInfo(
            "FEATURED COACH — STYLE OVERRIDE",
            fmt::format("Creator style preference saved as: <cy>{}</c>. It will be remembered next time you open Geometry Dash. Run FEATURE COACH to see its recommendations.", selected)
        );
    }

    void onAutoFixDuplicates(CCObject*) {
        int count = featured_coach::countSafeDuplicateBlocks(m_editorLayer);
        if (count == 0) {
            showFeaturedCoachInfo(
                "FEATURED COACH — AUTO FIX",
                "No exact duplicate plain blocks were found. This tool only checks standard block objects (ID 1) with identical serialized object data, and skips grouped, linked-group, or trigger objects."
            );
            return;
        }

        auto message = fmt::format(
            "Found {} exact duplicate plain blocks.\n\n"
            "Only identical, ungrouped standard blocks are included. Grouped blocks and triggers are skipped. Some duplicates may be intentional.\n\n"
            "Back up your level first. Remove these copies?",
            count
        );
        auto alert = FLAlertLayer::create(
            this,
            "FEATURED COACH — CONFIRM AUTO FIX",
            message,
            "CANCEL",
            "REMOVE",
            320.f
        );
        g_pendingCleanupAlert = alert;
        alert->show();
    }

    void FLAlert_Clicked(FLAlertLayer* alert, bool btn2) {
        if (alert == g_pendingCleanupAlert) {
            g_pendingCleanupAlert = nullptr;
            if (!btn2) return;
            int removed = featured_coach::removeSafeDuplicateBlocks(this, m_editorLayer);
            showFeaturedCoachInfo(
                "FEATURED COACH — AUTO FIX",
                fmt::format("Removed {} exact duplicate plain block(s). Check the result in the editor and use Undo if anything looks wrong.", removed)
            );
            return;
        }
        if (alert == g_pendingSkyAlert) {
            g_pendingSkyAlert = nullptr;
            if (!btn2) return;
            int added = featured_coach::addSkyAccents(m_editorLayer);
            showFeaturedCoachInfo(
                "FEATURED COACH — SKY ACCENTS",
                fmt::format("Added {} cloud decoration object(s). Each is a separate editor action; use Undo once per object to reverse the additions.", added)
            );
        }
        if (alert == g_pendingNatureAlert) {
            g_pendingNatureAlert = nullptr;
            if (!btn2) return;
            auto stats = featured_coach::analyze(m_editorLayer);
            int added = featured_coach::addNatureAccents(m_editorLayer, stats);
            showFeaturedCoachInfo(
                "FEATURED COACH — NATURE ACCENTS",
                fmt::format("Added {} section-aware cloud accent(s). Each is a separate editor action; use Undo once per object to reverse the additions.", added)
            );
            return;
        }
        if (alert == g_pendingBuildAlert) {
            g_pendingBuildAlert = nullptr;
            if (!btn2) { g_pendingBuildPlan.clear(); return; }
            if (!featured_coach::editorIsEmptyForAutoBuild(m_editorLayer)) {
                showFeaturedCoachInfo(
                    "FEATURED COACH — AUTO BUILD",
                    "The editor is no longer empty. No objects were added; clear the level or use a blank level before running the starter builder."
                );
                return;
            }
            int added = featured_coach::addAutoBuild(m_editorLayer, g_pendingBuildPlan);
            g_pendingBuildPlan.clear();
            showFeaturedCoachInfo(
                "FEATURED COACH — AUTO BUILD",
                fmt::format("Generated {} objects. The builder composed one section-directed design in a single forward pass. The level includes varied hazard groups, raised block formations, and creator-profile pacing. Visual theming remains limited, and the result is not physics-validated. Each object is a separate editor action; use Undo once per object to reverse it.", added)
            );
            return;
        }
    }

    void onAutoBuild(CCObject*) {
        if (!featured_coach::editorIsEmptyForAutoBuild(m_editorLayer)) {
            showFeaturedCoachInfo(
                "FEATURED COACH — AUTO BUILD",
                "The starter builder only runs in an empty editor (a normal Start Position marker is allowed). It will not add objects over an existing level."
            );
            return;
        }
        g_pendingBuildPlan = featured_coach::makeAutoBuildPlan();
        auto alert = FLAlertLayer::create(
            this,
            "FEATURED COACH — AUTO BUILD PREVIEW",
            fmt::format(
                "Build a starter level with {} objects?\n\n"
                "Featured Coach composes one design in a single forward pass, using section intent and style to shape its features. It no longer generates 48 competing layouts or picks a scoring winner.\n\n"
                "The builder checks layout structure and allows designed triple-spike groups, but gameplay is not physics-tested. Save a backup first.",
                g_pendingBuildPlan.size()
            ),
            "CANCEL",
            "BUILD",
            320.f
        );
        g_pendingBuildAlert = alert;
        alert->show();
    }

    void onAutoDecorateSky(CCObject*) {
        auto positions = featured_coach::skyAccentPositions(m_editorLayer);
        if (positions.empty()) {
            showFeaturedCoachInfo(
                "FEATURED COACH — SKY ACCENTS",
                "No sky accents are needed at the suggested positions. Either the level has no editable objects or matching cloud decorations are already nearby."
            );
            return;
        }

        auto message = fmt::format(
            "Add {} cloud decorations above the level?\n\n"
            "Nearby existing clouds are skipped. These are visual accents, not gameplay fixes. Back up your level first.",
            positions.size()
        );
        auto alert = FLAlertLayer::create(
            this,
            "FEATURED COACH — CONFIRM DECORATION",
            message,
            "CANCEL",
            "ADD",
            320.f
        );
        g_pendingSkyAlert = alert;
        alert->show();
    }

    void onAutoNatureDecorate(CCObject*) {
        auto stats = featured_coach::analyze(m_editorLayer);
        if (!featured_coach::natureStyleIsSelected(stats)) {
            showFeaturedCoachInfo(
                "FEATURED COACH — NATURE ACCENTS",
                "This decoration pass is limited to the Nature profile. Select Nature with CYCLE LEVEL STYLE, or let Auto Detect identify Nature as the strongest palette style with a score of at least 18. It will not guess from weak or blended signals."
            );
            return;
        }
        auto positions = featured_coach::natureAccentPositions(m_editorLayer, stats);
        if (positions.empty()) {
            showFeaturedCoachInfo(
                "FEATURED COACH — NATURE ACCENTS",
                "No eligible section needs an accent. Sections need at least six scanned objects, and existing clouds near suggested positions are skipped."
            );
            return;
        }
        auto alert = FLAlertLayer::create(
            this,
            "FEATURED COACH — NATURE DECORATION PREVIEW",
            fmt::format(
                "Add up to {} Nature-style cloud accents?\n\n"
                "The pass uses section density and skips nearby clouds. It does not inspect scenery or the player route. Back up your level first.",
                positions.size()
            ),
            "CANCEL",
            "ADD",
            320.f
        );
        g_pendingNatureAlert = alert;
        alert->show();
    }

    void runFeatureCheck(CCObject*) {
        auto stats = featured_coach::analyze(m_editorLayer);
        showFeaturedCoachInfo(
            "FEATURED COACH — FULL LEVEL AUDIT",
            featured_coach::buildReport(stats)
        );
    }
};

$on_mod(Loaded) {
    featured_coach::g_manualStyleIndex = std::clamp(
        Mod::get()->getSavedValue<int>("creator-style-index", 0),
        0,
        static_cast<int>(featured_coach::manualStyleOptions().size()) - 1
    );
    log::info("Featured Coach loaded. Saved creator style preference restored.");
}
// v0.54.0 rebuild: ensure the latest structure-progression reviewer is included.
