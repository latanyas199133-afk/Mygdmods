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

    // First procedural builder pass: create a clean, playable-looking starter
    // lane using only standard blocks and widely spaced single-spike hazards.
    // This is a deterministic template, not an AI judge or physics simulator.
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

    // Build several candidate layouts, score their hazard pacing and section
    // coverage, and keep the strongest candidate. This is a small heuristic
    // self-review pass, not machine learning or a substitute for playtesting.
    std::vector<BuildObject> makeAutoBuildCandidate(std::mt19937& rng) {
        std::vector<BuildObject> plan;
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

        // Eight intentional pacing sections: gentle opening, gradual ramp,
        // varied middle, recovery, harder build, variation, climax, and cooldown.
        // The random choices are made independently inside each section; these
        // weights guide pacing rather than selecting a fixed layout/pattern.
        std::array<std::array<int, 6>, 8> sectionWeights{{
            {{42, 4, 18, 20, 0, 16}},
            {{25, 12, 20, 16, 8, 19}},
            {{18, 18, 18, 16, 14, 16}},
            {{48, 3, 18, 18, 0, 13}},
            {{12, 20, 18, 12, 22, 16}},
            {{20, 14, 22, 18, 12, 14}},
            {{8, 24, 16, 12, 28, 12}},
            {{38, 5, 20, 20, 2, 15}}
        }};

        // Creator profiles influence the actual gameplay rhythm, not just the
        // decorative accents. The six columns represent the six generated
        // feature families; these weights bias decisions but never prescribe
        // a fixed sequence.
        if (g_manualStyleIndex == 8 || g_manualStyleIndex == 10) {
            // Boss Fight: opening tell, first attack, recovery, rising waves,
            // second recovery, faster pressure, climax, then a clear exit.
            sectionWeights = {{
                {{48, 4, 18, 18, 0, 12}},
                {{18, 24, 14, 10, 20, 14}},
                {{52, 3, 18, 17, 0, 10}},
                {{12, 22, 16, 12, 24, 14}},
                {{46, 4, 18, 18, 0, 14}},
                {{10, 20, 18, 12, 26, 14}},
                {{5, 28, 15, 10, 30, 12}},
                {{55, 3, 18, 16, 0, 8}}
            }};
        } else if (g_manualStyleIndex == 1 || g_manualStyleIndex == 6 || g_manualStyleIndex == 9 || g_manualStyleIndex == 14) {
            // Dark/Hell: deliberate tension, compact pressure bursts, pauses.
            sectionWeights = {{
                {{50, 3, 18, 18, 0, 11}},
                {{20, 18, 18, 14, 12, 18}},
                {{12, 22, 18, 12, 20, 16}},
                {{48, 3, 18, 18, 0, 13}},
                {{12, 22, 18, 12, 20, 16}},
                {{18, 18, 18, 14, 16, 16}},
                {{7, 26, 16, 10, 27, 14}},
                {{52, 3, 18, 17, 0, 10}}
            }};
        } else if (g_manualStyleIndex == 4 || g_manualStyleIndex == 7 || g_manualStyleIndex == 11) {
            // Nature/Underwater: more breathing room and fewer dense bursts.
            for (auto& weights : sectionWeights) {
                weights[0] += 10;
                weights[1] = std::max(2, weights[1] - 3);
                weights[4] = std::max(0, weights[4] - 5);
                weights[5] += 2;
            }
        } else if (g_manualStyleIndex == 5 || g_manualStyleIndex == 2 || g_manualStyleIndex == 12 || g_manualStyleIndex == 13) {
            // Tech/Glow: more frequent changes of feature type and momentum.
            for (size_t section = 1; section < 7; ++section) {
                sectionWeights[section][1] += 5;
                sectionWeights[section][2] += 3;
                sectionWeights[section][4] += 4;
                sectionWeights[section][0] = std::max(4, sectionWeights[section][0] - 8);
            }
        }

        int cursor = 10;
        while (cursor < length - 12) {
            int section = std::clamp(cursor * 8 / length, 0, 7);
            std::discrete_distribution<int> chooseFeature(
                sectionWeights[static_cast<size_t>(section)].begin(),
                sectionWeights[static_cast<size_t>(section)].end()
            );
            int type = chooseFeature(rng);
            int spacing = segmentLength(rng);
            // Busy sections receive slightly more breathing room after a
            // double hazard; recovery sections intentionally spread features.
            if (section == 0 || section == 3 || section == 7) spacing += 2;
            if (section == 6) spacing = std::max(7, spacing - 1);
            float x = startX + static_cast<float>(cursor) * grid;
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
            cursor += spacing;
        }

        if (g_manualStyleIndex == 4 || g_manualStyleIndex == 11) {
            for (int section = 1; section <= 4; ++section) {
                float x = startX + static_cast<float>(section * 22) * grid;
                plan.push_back({129, {x, groundY + 180.f + static_cast<float>(decoration(rng)) * 12.f}});
            }
        } else {
            for (int section = 1; section <= 4; ++section) {
                float x = startX + static_cast<float>(section * 22) * grid;
                plan.push_back({1, {x, groundY + grid * 3.f}});
                plan.push_back({1, {x + grid, groundY + grid * 3.f}});
            }
        }
        return plan;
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

    float scoreAutoBuildPlan(std::vector<BuildObject> const& plan) {
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        std::vector<int> hazardBlocks;
        std::set<int> raisedStructureColumns;
        int elevatedBlocks = 0;
        std::set<int> elevatedHeightBands;
        std::array<std::array<int, 6>, 8> sectionFeatures{};
        for (auto const& item : plan) {
            int block = static_cast<int>(std::round((item.position.x - startX) / grid));
            int section = std::clamp(block * 8 / 112, 0, 7);
            if (item.objectID == 8) {
                hazardBlocks.push_back(block);
            } else if (item.objectID == 1 && item.position.y > 15.f) {
                raisedStructureColumns.insert(block);
                ++elevatedBlocks;
                elevatedHeightBands.insert(static_cast<int>(std::round((item.position.y - 15.f) / 30.f)));
                int shapeType = item.position.y >= 105.f ? 3 : 2;
                ++sectionFeatures[static_cast<size_t>(section)][static_cast<size_t>(shapeType)];
            }
        }
        // A spike and a raised block occupying the same horizontal grid column
        // are a likely geometry conflict. This is only a conservative layout
        // warning; it does not model hitboxes or player movement.
        std::sort(hazardBlocks.begin(), hazardBlocks.end());
        std::vector<int> hazardGroupStarts;
        std::vector<int> hazardGroupEnds;
        std::array<int, 3> hazardGroupSizes{};
        std::vector<int> hazardGroupSizeSequence;
        for (size_t i = 0; i < hazardBlocks.size();) {
            size_t end = i + 1;
            while (end < hazardBlocks.size() && hazardBlocks[end] - hazardBlocks[end - 1] <= 1) ++end;
            int groupSize = static_cast<int>(end - i);
            hazardGroupSizeSequence.push_back(std::min(groupSize, 3));
            int block = hazardBlocks[i];
            hazardGroupStarts.push_back(block);
            hazardGroupEnds.push_back(hazardBlocks[end - 1]);
            ++hazardGroupSizes[static_cast<size_t>(groupSize == 1 ? 0 : (groupSize == 2 ? 1 : 2))];
            int section = std::clamp(block * 8 / 112, 0, 7);
            // Distinguish singles, doubles, and larger bursts so the reviewer
            // rewards genuine gameplay-feature variety instead of counting
            // every spike group as the same feature.
            int groupType = groupSize == 1 ? 0 : (groupSize == 2 ? 1 : 4);
            ++sectionFeatures[static_cast<size_t>(section)][static_cast<size_t>(groupType)];
            i = end;
        }
        float score = 0.f;
        for (int block : hazardBlocks) {
            if (raisedStructureColumns.count(block)) score -= 8.f;
        }

        // Review the approach space between hazards and raised structures.
        // A spike immediately beside a platform edge can read as cramped,
        // while a modest gap helps keep the two feature families distinct.
        // This is a grid-layout check, not a collision or player-physics test.
        int crampedHazardPlatformPairs = 0;
        int clearlySeparatedHazardPlatformPairs = 0;
        for (int block : hazardBlocks) {
            auto next = raisedStructureColumns.lower_bound(block);
            int nearestDistance = 1000;
            if (next != raisedStructureColumns.end()) {
                nearestDistance = std::min(nearestDistance, std::abs(*next - block));
            }
            if (next != raisedStructureColumns.begin()) {
                nearestDistance = std::min(nearestDistance, std::abs(*std::prev(next) - block));
            }
            if (nearestDistance == 1) ++crampedHazardPlatformPairs;
            else if (nearestDistance >= 2 && nearestDistance <= 4) {
                ++clearlySeparatedHazardPlatformPairs;
            }
        }
        score -= static_cast<float>(std::min(crampedHazardPlatformPairs, 6)) * 1.5f;
        score += static_cast<float>(std::min(clearlySeparatedHazardPlatformPairs, 6)) * 0.5f;

        // Compare complete raised structures, not just the total number of
        // elevated blocks. Track each structure's width and height silhouette so
        // repeated identical platforms do not dominate the generated level.
        std::vector<int> structureStarts;
        std::vector<int> structureWidths;
        std::set<std::string> distinctStructureProfiles;
        // Classify each complete height silhouette so the reviewer can reward
        // a mix of geometric forms, not merely different coordinate strings.
        std::set<int> distinctSilhouetteKinds;
        std::vector<int> silhouetteSequence;
        for (auto it = raisedStructureColumns.begin(); it != raisedStructureColumns.end();) {
            int first = *it;
            int previous = first;
            ++it;
            while (it != raisedStructureColumns.end() && *it - previous <= 1) {
                previous = *it;
                ++it;
            }
            structureStarts.push_back(first);
            structureWidths.push_back(previous - first + 1);

            // Encode the height of every column in this contiguous structure.
            // This distinguishes flat, stepped, rising, falling and peaked forms.
            std::string profile;
            std::vector<int> heights;
            for (int block = first; block <= previous; ++block) {
                int heightBand = 0;
                for (auto const& item : plan) {
                    if (item.objectID != 1 || item.position.y <= 15.f) continue;
                    int itemBlock = static_cast<int>(
                        std::round((item.position.x - startX) / grid)
                    );
                    if (itemBlock == block) {
                        heightBand = std::max(heightBand, static_cast<int>(
                            std::round((item.position.y - 15.f) / grid)
                        ));
                    }
                }
                heights.push_back(heightBand);
                profile += std::to_string(heightBand) + ",";
            }
            distinctStructureProfiles.insert(profile);

            bool nondecreasing = true;
            bool nonincreasing = true;
            bool allEqual = true;
            for (size_t index = 1; index < heights.size(); ++index) {
                if (heights[index] < heights[index - 1]) nondecreasing = false;
                if (heights[index] > heights[index - 1]) nonincreasing = false;
                if (heights[index] != heights.front()) allEqual = false;
            }
            int silhouetteKind = 5; // Irregular / mixed profile.
            if (allEqual) silhouetteKind = 0; // Flat.
            else if (nondecreasing) silhouetteKind = 1; // Rising.
            else if (nonincreasing) silhouetteKind = 2; // Falling.
            else {
                auto peak = std::max_element(heights.begin(), heights.end());
                auto valley = std::min_element(heights.begin(), heights.end());
                size_t peakIndex = static_cast<size_t>(peak - heights.begin());
                size_t valleyIndex = static_cast<size_t>(valley - heights.begin());
                bool formsPeak = peakIndex > 0 && peakIndex + 1 < heights.size();
                bool formsValley = valleyIndex > 0 && valleyIndex + 1 < heights.size();
                if (formsPeak) {
                    for (size_t index = 1; index <= peakIndex; ++index) {
                        if (heights[index] < heights[index - 1]) formsPeak = false;
                    }
                    for (size_t index = peakIndex + 1; index < heights.size(); ++index) {
                        if (heights[index] > heights[index - 1]) formsPeak = false;
                    }
                }
                if (formsValley) {
                    for (size_t index = 1; index <= valleyIndex; ++index) {
                        if (heights[index] > heights[index - 1]) formsValley = false;
                    }
                    for (size_t index = valleyIndex + 1; index < heights.size(); ++index) {
                        if (heights[index] < heights[index - 1]) formsValley = false;
                    }
                }
                if (formsPeak) silhouetteKind = 3; // Peaked.
                else if (formsValley) silhouetteKind = 4; // Valley.
            }
            distinctSilhouetteKinds.insert(silhouetteKind);
            silhouetteSequence.push_back(silhouetteKind);
        }
        // Reward a deliberate progression of raised-platform silhouettes along
        // the level, rather than merely collecting different shapes somewhere.
        int silhouetteTransitions = 0;
        int longestSilhouetteRun = silhouetteSequence.empty() ? 0 : 1;
        int currentSilhouetteRun = longestSilhouetteRun;
        for (size_t index = 1; index < silhouetteSequence.size(); ++index) {
            if (silhouetteSequence[index] != silhouetteSequence[index - 1]) {
                ++silhouetteTransitions;
                currentSilhouetteRun = 1;
            } else {
                ++currentSilhouetteRun;
                longestSilhouetteRun = std::max(longestSilhouetteRun, currentSilhouetteRun);
            }
        }
        score += static_cast<float>(std::min(silhouetteTransitions, 4)) * 1.5f;
        if (longestSilhouetteRun >= 3) {
            score -= static_cast<float>(longestSilhouetteRun - 2) * 1.25f;
        }
        std::set<int> distinctStructureWidths(structureWidths.begin(), structureWidths.end());
        score += static_cast<float>(std::min<size_t>(distinctStructureWidths.size(), 3)) * 1.5f;
        score += static_cast<float>(std::min<size_t>(distinctStructureProfiles.size(), 5)) * 1.5f;
        score += static_cast<float>(std::min<size_t>(distinctSilhouetteKinds.size(), 4)) * 2.f;
        if (structureWidths.size() > 0 &&
            distinctStructureWidths.size() == 1 && structureWidths.size() >= 3) {
            score -= 2.f;
        }
        std::array<std::vector<int>, 8> sectionFeatureStarts;
        std::array<int, 8> sectionHazardGroups{};
        std::array<int, 8> sectionRaisedStructures{};
        for (int block : hazardGroupStarts) {
            int section = std::clamp(block * 8 / 112, 0, 7);
            sectionFeatureStarts[static_cast<size_t>(section)].push_back(block);
            ++sectionHazardGroups[static_cast<size_t>(section)];
        }
        for (int block : structureStarts) {
            int section = std::clamp(block * 8 / 112, 0, 7);
            sectionFeatureStarts[static_cast<size_t>(section)].push_back(block);
            ++sectionRaisedStructures[static_cast<size_t>(section)];
        }
        for (size_t section = 0; section < sectionFeatureStarts.size(); ++section) {
            auto& starts = sectionFeatureStarts[section];
            std::sort(starts.begin(), starts.end());
            // The six middle sections should each contain at least one
            // recognizable gameplay feature, but should not become cluttered.
            if (section >= 1 && section <= 6) {
                if (starts.empty()) score -= 4.f;
                else score += 2.f;
                if (starts.size() > 4) {
                    score -= static_cast<float>(starts.size() - 4) * 2.f;
                }
            }
            for (size_t index = 1; index < starts.size(); ++index) {
                int gap = starts[index] - starts[index - 1];
                if (gap < 4) score -= static_cast<float>(4 - gap) * 3.5f;
                else if (gap >= 6 && gap <= 11) score += 1.5f;
            }
        }

        // Evaluate the level's section-by-section density contour. A good
        // layout alternates quieter, balanced, and busier passages instead
        // of keeping every section at the same intensity.
        std::vector<int> sectionDensityBands;
        sectionDensityBands.reserve(sectionFeatureStarts.size());
        for (const auto& starts : sectionFeatureStarts) {
            const int featureCount = static_cast<int>(starts.size());
            sectionDensityBands.push_back(featureCount <= 1 ? 0 : (featureCount <= 3 ? 1 : 2));
        }
        int densityBandTransitions = 0;
        int longestDensityBandRun = sectionDensityBands.empty() ? 0 : 1;
        int currentDensityBandRun = longestDensityBandRun;
        for (size_t index = 1; index < sectionDensityBands.size(); ++index) {
            if (sectionDensityBands[index] != sectionDensityBands[index - 1]) {
                ++densityBandTransitions;
                currentDensityBandRun = 1;
            } else {
                ++currentDensityBandRun;
                longestDensityBandRun = std::max(longestDensityBandRun, currentDensityBandRun);
            }
        }
        score += static_cast<float>(std::min(densityBandTransitions, 4)) * 1.25f;
        if (longestDensityBandRun >= 4) {
            score -= static_cast<float>(longestDensityBandRun - 3) * 1.5f;
        }

        // Review the handoff between obstacle passages and raised structures.
        // Sections that use both feature families can create more interesting
        // combinations, while changing the dominant family gives the level
        // clearer structural chapters instead of one repeated arrangement.
        std::vector<int> sectionFeatureLeads;
        sectionFeatureLeads.reserve(sectionFeatureStarts.size());
        int mixedFeatureSections = 0;
        for (size_t section = 0; section < sectionFeatureStarts.size(); ++section) {
            const int hazards = sectionHazardGroups[section];
            const int structures = sectionRaisedStructures[section];
            if (hazards > 0 && structures > 0) ++mixedFeatureSections;
            sectionFeatureLeads.push_back(
                hazards == structures ? 0 : (hazards > structures ? 1 : 2)
            );
        }
        score += static_cast<float>(std::min(mixedFeatureSections, 4)) * 1.5f;
        int featureLeadTransitions = 0;
        int longestFeatureLeadRun = sectionFeatureLeads.empty() ? 0 : 1;
        int currentFeatureLeadRun = longestFeatureLeadRun;
        for (size_t index = 1; index < sectionFeatureLeads.size(); ++index) {
            if (sectionFeatureLeads[index] != sectionFeatureLeads[index - 1]) {
                ++featureLeadTransitions;
                currentFeatureLeadRun = 1;
            } else {
                ++currentFeatureLeadRun;
                longestFeatureLeadRun = std::max(longestFeatureLeadRun, currentFeatureLeadRun);
            }
        }
        score += static_cast<float>(std::min(featureLeadTransitions, 4)) * 1.25f;
        if (longestFeatureLeadRun >= 5) {
            score -= static_cast<float>(longestFeatureLeadRun - 4) * 1.25f;
        }

        // Give each pacing section a little breathing room at its edges.
        // Features pushed directly against a section boundary can make two
        // adjacent chapters feel fused together, so prefer a small lead-in
        // and a short recovery margin without forcing empty sections.
        int sectionsWithCleanEntry = 0;
        int sectionsWithCleanExit = 0;
        for (size_t section = 0; section < sectionFeatureStarts.size(); ++section) {
            const auto& starts = sectionFeatureStarts[section];
            if (starts.empty()) continue;
            const int sectionStart = static_cast<int>(section) * 14;
            const int sectionEnd = sectionStart + 13;
            if (starts.front() - sectionStart >= 2) ++sectionsWithCleanEntry;
            if (sectionEnd - starts.back() >= 2) ++sectionsWithCleanExit;
        }
        score += static_cast<float>(std::min(sectionsWithCleanEntry, 6)) * 0.5f;
        score += static_cast<float>(std::min(sectionsWithCleanExit, 6)) * 0.5f;

        int groups = static_cast<int>(hazardGroupStarts.size());
        // Review the order of obstacle sizes, not just the total counts. A
        // sequence that alternates singles, doubles and triples creates more
        // deliberate gameplay phrasing than repeating one group size in a row.
        int sizeChanges = 0;
        int longestSameSizeRun = 1;
        int currentSameSizeRun = 1;
        for (size_t index = 1; index < hazardGroupSizeSequence.size(); ++index) {
            if (hazardGroupSizeSequence[index] != hazardGroupSizeSequence[index - 1]) {
                ++sizeChanges;
                currentSameSizeRun = 1;
            } else {
                ++currentSameSizeRun;
                longestSameSizeRun = std::max(longestSameSizeRun, currentSameSizeRun);
            }
        }
        score += static_cast<float>(std::min(sizeChanges, 5)) * 1.25f;
        if (longestSameSizeRun >= 4) {
            score -= static_cast<float>(longestSameSizeRun - 3) * 1.5f;
        }

        // Review short gameplay phrases as complete motifs: obstacle sizes plus
        // the spacing rhythm between them. This rewards varied combinations,
        // rather than treating size variety and gap variety as unrelated totals.
        // Motifs are descriptive layout patterns, not simulated jump solutions.
        std::map<std::string, int> phraseMotifCounts;
        std::set<std::string> distinctPhraseMotifs;
        for (size_t index = 0; index + 2 < hazardGroupSizeSequence.size(); ++index) {
            auto gapBand = [](int gap) {
                if (gap <= 5) return 0;       // Tight
                if (gap <= 10) return 1;      // Medium
                if (gap <= 16) return 2;      // Open
                return 3;                     // Extended
            };
            int firstGap = hazardGroupStarts[index + 1] - hazardGroupStarts[index];
            int secondGap = hazardGroupStarts[index + 2] - hazardGroupStarts[index + 1];
            std::string motif = fmt::format("{}-{}-{}|{}-{}",
                hazardGroupSizeSequence[index],
                hazardGroupSizeSequence[index + 1],
                hazardGroupSizeSequence[index + 2],
                gapBand(firstGap),
                gapBand(secondGap));
            ++phraseMotifCounts[motif];
            distinctPhraseMotifs.insert(motif);
        }
        score += static_cast<float>(std::min<size_t>(distinctPhraseMotifs.size(), 4)) * 1.75f;
        for (auto const& [motif, count] : phraseMotifCounts) {
            if (count >= 3) score -= static_cast<float>(count - 2) * 1.25f;
        }
        // Reward more than one hazard-group size and more than one raised
        // structure height. These checks discourage repetitive one-note layouts.
        int hazardSizeKinds = 0;
        for (int count : hazardGroupSizes) if (count > 0) ++hazardSizeKinds;
        score += static_cast<float>(hazardSizeKinds) * 3.f;
        score += static_cast<float>(std::min<size_t>(elevatedHeightBands.size(), 4)) * 2.f;
        if (groups > 0 && hazardGroupSizes[0] == groups) score -= 5.f;
        score += 20.f - std::abs(groups - 7) * 3.f;
        std::array<int, 8> groupSections{};
        for (int block : hazardGroupStarts) {
            int section = std::clamp(block * 8 / 112, 0, 7);
            ++groupSections[section];
        }
        int coveredSections = 0;
        for (int count : groupSections) if (count > 0) ++coveredSections;
        score += static_cast<float>(coveredSections) * 5.f;
        for (size_t i = 1; i < hazardGroupStarts.size(); ++i) {
            int gap = hazardGroupStarts[i] - hazardGroupStarts[i - 1];
            if (gap >= 8 && gap <= 16) score += 4.f;
            else if (gap < 6) score -= static_cast<float>(6 - gap) * 7.f;
            else score -= 1.f;
        }
        // Reward varied recovery intervals instead of allowing every hazard
        // group to fall into the same repeated rhythm. These are broad spacing
        // bands, not jump-distance or physics guarantees.
        std::set<int> pacingGapBands;
        std::map<int, int> exactPacingGaps;
        for (size_t i = 1; i < hazardGroupStarts.size(); ++i) {
            int gap = hazardGroupStarts[i] - hazardGroupStarts[i - 1];
            ++exactPacingGaps[gap];
            if (gap <= 5) pacingGapBands.insert(0);       // Tight
            else if (gap <= 10) pacingGapBands.insert(1); // Medium
            else if (gap <= 16) pacingGapBands.insert(2);// Open
            else pacingGapBands.insert(3);               // Extended
        }
        score += static_cast<float>(std::min<size_t>(pacingGapBands.size(), 3)) * 2.f;
        if (exactPacingGaps.size() == 1 && hazardGroupStarts.size() >= 4) {
            score -= 3.f;
        } else {
            for (auto const& [gap, count] : exactPacingGaps) {
                if (count >= 3) score -= static_cast<float>(count - 2) * 0.75f;
            }
        }
        // Estimate recovery space from the previous group's full width.
        // Wider bursts generally need more runway before the next jump demand.
        // This is a pacing heuristic only; it does not simulate player physics.
        for (size_t i = 1; i < hazardGroupStarts.size(); ++i) {
            int clearBlocks = hazardGroupStarts[i] - hazardGroupEnds[i - 1] - 1;
            int previousGroupWidth = hazardGroupEnds[i - 1] - hazardGroupStarts[i - 1] + 1;
            int nextGroupWidth = hazardGroupEnds[i] - hazardGroupStarts[i] + 1;
            // Give a wider incoming burst a little more approach room too.
            // This remains a coarse grid-spacing heuristic, not a jump simulation.
            int demandingGroupWidth = std::max(previousGroupWidth, nextGroupWidth);
            int minimumClearBlocks = 2 + std::clamp(demandingGroupWidth, 1, 3);
            if (clearBlocks < minimumClearBlocks) {
                score -= static_cast<float>(minimumClearBlocks - clearBlocks) * 7.f;
            } else if (clearBlocks >= minimumClearBlocks + 1 &&
                       clearBlocks <= minimumClearBlocks + 6) {
                score += 2.5f;
            }
        }
        // Review the rhythm of actual clear space after each hazard group.
        // Different clear-space bands help the level breathe instead of repeating
        // one identical recovery interval throughout. These are grid heuristics,
        // not jump-distance or player-physics guarantees.
        std::set<int> recoveryGapBands;
        std::map<int, int> exactRecoveryGaps;
        for (size_t i = 1; i < hazardGroupStarts.size(); ++i) {
            int clearBlocks = hazardGroupStarts[i] - hazardGroupEnds[i - 1] - 1;
            ++exactRecoveryGaps[clearBlocks];
            if (clearBlocks <= 2) recoveryGapBands.insert(0);       // Tight
            else if (clearBlocks <= 5) recoveryGapBands.insert(1);  // Short
            else if (clearBlocks <= 9) recoveryGapBands.insert(2);  // Comfortable
            else recoveryGapBands.insert(3);                        // Extended
        }
        score += static_cast<float>(std::min<size_t>(recoveryGapBands.size(), 3)) * 1.5f;
        for (auto const& [gap, count] : exactRecoveryGaps) {
            if (count >= 4) score -= static_cast<float>(count - 3) * 0.8f;
        }

        // Check recovery-gap variety section by section so one varied stretch
        // cannot hide several repetitive stretches elsewhere in the level.
        // A gap belongs to the section containing its midpoint.
        std::array<std::array<int, 4>, 8> sectionRecoveryBands{};
        for (size_t i = 1; i < hazardGroupStarts.size(); ++i) {
            int clearBlocks = hazardGroupStarts[i] - hazardGroupEnds[i - 1] - 1;
            int gapBand = clearBlocks <= 2 ? 0 :
                (clearBlocks <= 5 ? 1 : (clearBlocks <= 9 ? 2 : 3));
            int midpoint = (hazardGroupEnds[i - 1] + hazardGroupStarts[i]) / 2;
            int section = std::clamp(midpoint * 8 / 112, 0, 7);
            ++sectionRecoveryBands[static_cast<size_t>(section)][static_cast<size_t>(gapBand)];
        }
        std::array<int, 8> dominantRecoveryBands{};
        dominantRecoveryBands.fill(-1);
        for (size_t section = 0; section < sectionRecoveryBands.size(); ++section) {
            int totalGaps = 0;
            int variety = 0;
            int largestBandCount = 0;
            for (size_t band = 0; band < sectionRecoveryBands[section].size(); ++band) {
                int count = sectionRecoveryBands[section][band];
                totalGaps += count;
                if (count > 0) ++variety;
                if (count > largestBandCount) {
                    largestBandCount = count;
                    dominantRecoveryBands[section] = static_cast<int>(band);
                }
            }
            if (totalGaps >= 2 && variety >= 2) score += 1.2f;
            else if (totalGaps >= 3 && variety == 1) score -= 1.f;
        }
        for (size_t section = 1; section < dominantRecoveryBands.size(); ++section) {
            int previousBand = dominantRecoveryBands[section - 1];
            int currentBand = dominantRecoveryBands[section];
            if (previousBand < 0 || currentBand < 0) continue;
            if (previousBand != currentBand) score += 0.5f;
            else score -= 0.75f;
        }
        score += 12.f - std::abs(elevatedBlocks - 10) * 0.8f;

        // Reward sections that contain more than one kind of gameplay feature,
        // while keeping the opening/recovery/finale less crowded.
        for (size_t section = 0; section < sectionFeatures.size(); ++section) {
            int featureKinds = 0;
            int featureCount = 0;
            for (int count : sectionFeatures[section]) {
                if (count > 0) ++featureKinds;
                featureCount += count;
            }
            if (featureKinds >= 2) score += 2.5f;
            if (featureCount > 7) score -= static_cast<float>(featureCount - 7) * 1.5f;
            if ((section == 0 || section == 3 || section == 7) && featureCount > 5) {
                score -= static_cast<float>(featureCount - 5) * 2.f;
            }
        }
        // Reward intentional changes in the dominant gameplay feature from
        // one middle section to the next. This nudges the generator away from
        // six sections that all feel like the same obstacle recipe.
        std::array<int, 8> dominantSectionKinds{};
        dominantSectionKinds.fill(-1);
        for (size_t section = 1; section <= 6; ++section) {
            int largestCount = 0;
            for (size_t kind = 0; kind < sectionFeatures[section].size(); ++kind) {
                if (sectionFeatures[section][kind] > largestCount) {
                    largestCount = sectionFeatures[section][kind];
                    dominantSectionKinds[section] = static_cast<int>(kind);
                }
            }
        }
        for (size_t section = 2; section <= 6; ++section) {
            int previousKind = dominantSectionKinds[section - 1];
            int currentKind = dominantSectionKinds[section];
            if (previousKind < 0 || currentKind < 0) continue;
            if (previousKind != currentKind) score += 2.f;
            else score -= 1.5f;
        }

        // Keep the first and final stretch clear so the player has time to
        // enter/exit the sequence rather than meeting an immediate hazard.
        for (int block : hazardGroupStarts) {
            if (block < 8) score -= 10.f;
            if (block > 103) score -= 10.f;
        }
        return score;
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

    std::vector<BuildObject> repairAutoBuildPlan(std::vector<BuildObject> const& input);

    // Diagnose the weakest section that can actually be refined. The score
    // considers hazard-group coverage, feature-type variety, and elevated
    // structure presence; it intentionally avoids claiming physics validation.
    int weakestRefinableSection(
        std::vector<BuildObject> const& plan,
        std::vector<std::vector<int>> const& groups,
        bool includeEmptySections = false
    ) {
        constexpr int levelLength = 112;
        std::array<int, 8> groupCounts{};
        std::array<int, 8> elevatedCounts{};
        std::array<std::array<bool, 3>, 8> featureKinds{};
        std::array<int, 8> featureTotals{};
        for (auto const& group : groups) {
            if (group.empty()) continue;
            int section = std::clamp(group.front() * 8 / levelLength, 0, 7);
            ++groupCounts[static_cast<size_t>(section)];
            int kind = group.size() == 1 ? 0 : (group.size() == 2 ? 1 : 2);
            featureKinds[static_cast<size_t>(section)][static_cast<size_t>(kind)] = true;
            ++featureTotals[static_cast<size_t>(section)];
        }
        for (auto const& item : plan) {
            if (item.objectID != 1 || item.position.y <= 15.f) continue;
            int block = static_cast<int>(std::round((item.position.x - 150.f) / 30.f));
            int section = std::clamp(block * 8 / levelLength, 0, 7);
            ++elevatedCounts[static_cast<size_t>(section)];
        }

        int weakest = -1;
        float weakestScore = std::numeric_limits<float>::infinity();
        for (int section = 0; section < 8; ++section) {
            // The first and final sections are intentional entry/exit breathing
            // room. Whole-section rebuilding should focus on the six middle
            // gameplay sections, including any that have no hazards yet.
            if (includeEmptySections && (section == 0 || section == 7)) continue;
            if (!includeEmptySections && groupCounts[static_cast<size_t>(section)] == 0) continue;
            int kinds = 0;
            for (bool present : featureKinds[static_cast<size_t>(section)]) {
                if (present) ++kinds;
            }
            float quality =
                static_cast<float>(groupCounts[static_cast<size_t>(section)]) * 3.f +
                static_cast<float>(kinds) * 2.f +
                (elevatedCounts[static_cast<size_t>(section)] > 0 ? 2.f : 0.f);
            if (featureTotals[static_cast<size_t>(section)] > 5) {
                quality -= static_cast<float>(featureTotals[static_cast<size_t>(section)] - 5) * 1.5f;
            }
            if (quality < weakestScore) {
                weakestScore = quality;
                weakest = section;
            }
        }
        return weakest;
    }

    // Iterative local refinement: identify complete contiguous spike groups,
    // try small horizontal shifts within their original pacing section, and keep
    // a mutation only when the same heuristic reviewer scores it higher.
    // Moving the whole group preserves its internal single/double/burst shape.
    std::vector<BuildObject> refineAutoBuildPlan(
        std::vector<BuildObject> best, std::mt19937& rng
    ) {
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        constexpr int levelLength = 112;
        constexpr int rounds = 4;
        constexpr int trialsPerRound = 18;

        for (int round = 0; round < rounds; ++round) {
            float bestScore = scoreAutoBuildPlan(best);
            std::vector<int> hazardBlocks;
            for (auto const& item : best) {
                if (item.objectID == 8) {
                    hazardBlocks.push_back(static_cast<int>(
                        std::round((item.position.x - startX) / grid)
                    ));
                }
            }
            std::sort(hazardBlocks.begin(), hazardBlocks.end());
            std::vector<std::vector<int>> groups;
            for (int block : hazardBlocks) {
                if (groups.empty() || block - groups.back().back() > 1) {
                    groups.push_back({block});
                } else {
                    groups.back().push_back(block);
                }
            }
            if (groups.empty()) break;

            std::uniform_int_distribution<int> chooseShift(0, 3);
            for (int trial = 0; trial < trialsPerRound; ++trial) {
                if (groups.empty()) break;
                // Focus mutation attempts on the weakest section with a
                // movable hazard group instead of spending trials uniformly.
                int targetSection = weakestRefinableSection(best, groups);
                std::vector<size_t> eligibleGroups;
                for (size_t index = 0; index < groups.size(); ++index) {
                    if (!groups[index].empty() &&
                        std::clamp(groups[index].front() * 8 / levelLength, 0, 7) == targetSection) {
                        eligibleGroups.push_back(index);
                    }
                }
                if (eligibleGroups.empty()) {
                    for (size_t index = 0; index < groups.size(); ++index) eligibleGroups.push_back(index);
                }
                std::uniform_int_distribution<size_t> chooseGroup(0, eligibleGroups.size() - 1);
                auto const& group = groups[eligibleGroups[chooseGroup(rng)]];
                int section = std::clamp(group.front() * 8 / levelLength, 0, 7);
                int sectionStart = section * levelLength / 8;
                int sectionEnd = (section + 1) * levelLength / 8 - 1;
                static constexpr int shifts[] = {-4, -2, 2, 4};
                int shift = shifts[chooseShift(rng)];
                int newStart = group.front() + shift;
                int newEnd = group.back() + shift;
                if (newStart < std::max(8, sectionStart) ||
                    newEnd > std::min(103, sectionEnd)) continue;

                std::set<int> occupied;
                bool collision = false;
                std::set<int> raisedColumns;
                for (auto const& item : best) {
                    if (item.objectID == 1 && item.position.y > 15.f) {
                        raisedColumns.insert(static_cast<int>(std::round((item.position.x - startX) / grid)));
                    }
                }
                for (int block = newStart; block <= newEnd; ++block) {
                    if (raisedColumns.count(block)) { collision = true; break; }
                }
                if (collision) continue;
                for (int block : hazardBlocks) {
                    if (block < group.front() || block > group.back()) occupied.insert(block);
                }
                for (int block = newStart; block <= newEnd; ++block) {
                    if (occupied.count(block)) { collision = true; break; }
                }
                if (collision) continue;

                std::vector<BuildObject> candidate;
                candidate.reserve(best.size());
                for (auto const& item : best) {
                    if (item.objectID != 8) {
                        candidate.push_back(item);
                        continue;
                    }
                    int block = static_cast<int>(std::round(
                        (item.position.x - startX) / grid
                    ));
                    if (block < group.front() || block > group.back()) {
                        candidate.push_back(item);
                    } else {
                        candidate.push_back({8, {
                            startX + static_cast<float>(block + shift) * grid,
                            item.position.y
                        }});
                    }
                }
                candidate = repairAutoBuildPlan(candidate);
                if (!isAutoBuildPlanStructurallyValid(candidate)) continue;
                float candidateScore = scoreAutoBuildPlan(candidate);
                if (candidateScore > bestScore) {
                    bestScore = candidateScore;
                    best = std::move(candidate);
                    // Refresh the group map after accepting a mutation, so later
                    // trials never use stale group coordinates.
                    hazardBlocks.clear();
                    for (auto const& item : best) {
                        if (item.objectID == 8) hazardBlocks.push_back(
                            static_cast<int>(std::round((item.position.x - startX) / grid))
                        );
                    }
                    std::sort(hazardBlocks.begin(), hazardBlocks.end());
                    groups.clear();
                    for (int block : hazardBlocks) {
                        if (groups.empty() || block - groups.back().back() > 1)
                            groups.push_back({block});
                        else groups.back().push_back(block);
                    }
                    if (groups.empty()) break;
                }
            }
        }
        return best;
    }

    // Rebuild one raised-structure element in the weakest section by
    // testing alternate height bands. The column stays fixed, so this changes
    // the shape profile without adding hazards or moving the whole feature.
    std::vector<BuildObject> refineSectionStructureHeights(
        std::vector<BuildObject> best,
        std::vector<std::vector<int>> const& hazardGroups,
        std::mt19937& rng
    ) {
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        // Include empty sections so a section with no hazards can be selected
        // for rebuilding instead of repeatedly polishing only populated areas.
        int section = weakestRefinableSection(best, hazardGroups, true);
        if (section < 0) return best;

        std::set<int> hazardColumns;
        for (auto const& item : best) {
            if (item.objectID == 8) {
                hazardColumns.insert(static_cast<int>(std::round((item.position.x - startX) / grid)));
            }
        }
        std::vector<size_t> eligible;
        for (size_t i = 0; i < best.size(); ++i) {
            auto const& item = best[i];
            if (item.objectID != 1 || item.position.y <= 15.f) continue;
            int block = static_cast<int>(std::round((item.position.x - startX) / grid));
            if (std::clamp(block * 8 / 112, 0, 7) == section &&
                !hazardColumns.count(block)) eligible.push_back(i);
        }
        if (eligible.empty()) return best;

        std::shuffle(eligible.begin(), eligible.end(), rng);
        float bestScore = scoreAutoBuildPlan(best);
        static constexpr float heightBands[] = {75.f, 105.f, 135.f};
        std::vector<BuildObject> improved = best;
        for (size_t index : eligible) {
            for (float height : heightBands) {
                if (std::abs(best[index].position.y - height) < 1.f) continue;
                auto candidate = best;
                candidate[index].position.y = height;
                if (!isAutoBuildPlanStructurallyValid(candidate)) continue;
                float score = scoreAutoBuildPlan(candidate);
                if (score > bestScore) {
                    bestScore = score;
                    improved = std::move(candidate);
                }
            }
            // A single accepted structural rebuild per pass keeps mutations
            // local and prevents the reviewer from flattening an entire section.
            if (bestScore > scoreAutoBuildPlan(best)) break;
        }
        return improved;
    }

    // Rebuild a complete contiguous raised-block feature in the weakest
    // section. Unlike the height-only pass, this tests distinct silhouettes
    // (flat, rising, falling, and peaked) while preserving the feature's span.
    std::vector<BuildObject> rebuildWeakSectionFeature(
        std::vector<BuildObject> best,
        std::vector<std::vector<int>> const& hazardGroups
    ) {
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        int section = weakestRefinableSection(best, hazardGroups);
        if (section < 0) return best;

        std::set<int> hazardColumns;
        std::set<int> raisedColumns;
        for (auto const& item : best) {
            int block = static_cast<int>(std::round((item.position.x - startX) / grid));
            if (item.objectID == 8) hazardColumns.insert(block);
            if (item.objectID == 1 && item.position.y > 15.f) raisedColumns.insert(block);
        }

        std::vector<std::vector<int>> structures;
        for (int block : raisedColumns) {
            if (structures.empty() || block - structures.back().back() > 1) {
                structures.push_back({block});
            } else {
                structures.back().push_back(block);
            }
        }
        std::vector<std::vector<int>> candidates;
        for (auto const& structure : structures) {
            if (structure.empty()) continue;
            int structureSection = std::clamp(structure.front() * 8 / 112, 0, 7);
            if (structureSection != section) continue;
            bool safe = true;
            for (int block : structure) {
                if (hazardColumns.count(block)) safe = false;
            }
            if (safe) candidates.push_back(structure);
        }
        if (candidates.empty()) return best;

        float bestScore = scoreAutoBuildPlan(best);
        std::vector<BuildObject> improved = best;
        for (auto const& structure : candidates) {
            int first = structure.front();
            int last = structure.back();
            int span = last - first + 1;
            if (span < 2) continue;

            for (int variant = 0; variant < 4; ++variant) {
                std::vector<BuildObject> candidate;
                candidate.reserve(best.size() + 2);
                for (auto const& item : best) {
                    if (item.objectID == 1 && item.position.y > 15.f) {
                        int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                        if (block >= first && block <= last) continue;
                    }
                    candidate.push_back(item);
                }

                for (int offset = 0; offset < span; ++offset) {
                    int height = 2;
                    if (variant == 0) height = 3;
                    else if (variant == 1) height = 2 + std::min(offset, 2);
                    else if (variant == 2) height = 2 + std::min(span - 1 - offset, 2);
                    else height = 2 + (offset == span / 2 ? 2 : (offset % 2));
                    candidate.push_back({1, {
                        startX + static_cast<float>(first + offset) * grid,
                        15.f + static_cast<float>(height) * grid
                    }});
                }
                candidate = repairAutoBuildPlan(candidate);
                if (!isAutoBuildPlanStructurallyValid(candidate)) continue;
                float score = scoreAutoBuildPlan(candidate);
                if (score > bestScore) {
                    bestScore = score;
                    improved = std::move(candidate);
                }
            }

            // v0.34: relocation keeps a feature inside its pacing section and preserves its silhouette.
    // Also test moving the entire feature within its own pacing section.
            // Preserve every block's relative height and spacing; reject moves
            // that collide with hazards or another raised feature.
            int sectionStart = section * 14;
            int sectionEnd = section == 7 ? 111 : sectionStart + 13;
            for (int shift : {-3, -2, -1, 1, 2, 3}) {
                int movedFirst = first + shift;
                int movedLast = last + shift;
                if (movedFirst < sectionStart || movedLast > sectionEnd) continue;
                bool blocked = false;
                for (int block = movedFirst; block <= movedLast; ++block) {
                    if (hazardColumns.count(block)) blocked = true;
                    if (raisedColumns.count(block) &&
                        (block < first || block > last)) blocked = true;
                }
                if (blocked) continue;

                std::vector<BuildObject> candidate;
                candidate.reserve(best.size());
                for (auto const& item : best) {
                    if (item.objectID == 1 && item.position.y > 15.f) {
                        int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                        if (block >= first && block <= last) {
                            candidate.push_back({item.objectID, {
                                item.position.x + static_cast<float>(shift) * grid,
                                item.position.y
                            }});
                            continue;
                        }
                    }
                    candidate.push_back(item);
                }
                candidate = repairAutoBuildPlan(candidate);
                if (!isAutoBuildPlanStructurallyValid(candidate)) continue;
                float score = scoreAutoBuildPlan(candidate);
                if (score > bestScore) {
                    bestScore = score;
                    improved = std::move(candidate);
                }
            }
        }
        return improved;
    }

    // Rebuild an entire weak pacing section using independently generated
    // feature decisions from a fresh candidate. The ground lane is preserved;
    // only spikes and raised blocks in the target section are replaced. The
    // full-level reviewer decides whether the rebuilt section is actually better.
    std::vector<BuildObject> rebuildWeakSection(
        std::vector<BuildObject> best,
        std::vector<std::vector<int>> const& hazardGroups,
        std::mt19937& rng
    ) {
        constexpr float startX = 150.f;
        constexpr float grid = 30.f;
        constexpr int levelLength = 112;
        int section = weakestRefinableSection(best, hazardGroups, true);
        if (section < 0) return best;

        float bestScore = scoreAutoBuildPlan(best);
        std::vector<BuildObject> improved = best;
        // A small set of fresh section proposals avoids turning this into an
        // expensive brute-force search while allowing the section to be remade.
        for (int attempt = 0; attempt < 16; ++attempt) {
            auto proposal = makeAutoBuildCandidate(rng);
            std::vector<BuildObject> candidate;
            candidate.reserve(best.size() + 12);
            for (auto const& item : best) {
                int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                int itemSection = std::clamp(block * 8 / levelLength, 0, 7);
                bool replaceableFeature = itemSection == section &&
                    (item.objectID == 8 || (item.objectID == 1 && item.position.y > 15.f));
                if (!replaceableFeature) candidate.push_back(item);
            }
            for (auto const& item : proposal) {
                if (item.objectID != 8 && !(item.objectID == 1 && item.position.y > 15.f)) continue;
                int block = static_cast<int>(std::round((item.position.x - startX) / grid));
                if (std::clamp(block * 8 / levelLength, 0, 7) == section) {
                    candidate.push_back(item);
                }
            }
            candidate = repairAutoBuildPlan(candidate);
            if (!isAutoBuildPlanStructurallyValid(candidate)) continue;
            float score = scoreAutoBuildPlan(candidate);
            if (score > bestScore) {
                bestScore = score;
                improved = std::move(candidate);
            }
        }
        return improved;
    }

    std::vector<BuildObject> makeAutoBuildPlan() {
        std::random_device source;
        std::mt19937 rng(source());
        std::vector<BuildObject> best;
        float bestScore = -std::numeric_limits<float>::infinity();
        // More candidates give the heuristic reviewer a wider pool of
        // independently generated layouts to compare before building.
        for (int attempt = 0; attempt < 48; ++attempt) {
            auto candidate = repairAutoBuildPlan(makeAutoBuildCandidate(rng));
            if (!isAutoBuildPlanStructurallyValid(candidate)) continue;
            float score = scoreAutoBuildPlan(candidate);
            if (score > bestScore) {
                bestScore = score;
                best = std::move(candidate);
            }
        }
        // v0.39: Never hand an empty or structurally invalid plan to the editor. If
        // random generation fails every validation attempt, use a safe floor
        // lane as a recoverable baseline rather than placing a broken layout.
        if (best.empty()) {
            best.reserve(112);
            for (int block = 0; block < 112; ++block) {
                best.push_back({1, {
                    150.f + static_cast<float>(block) * 30.f,
                    15.f
                }});
            }
        }
        // Run several rounds of local mutation and retain only improvements.
        // This is genuine iterative refinement of the selected layout, although
        // the score remains heuristic and does not validate jump physics.
        best = refineAutoBuildPlan(std::move(best), rng);

        // Re-evaluate section weakness after hazard refinement, then try a
        // structure-height rebuild in that section without adding spikes.
        std::vector<int> finalHazards;
        for (auto const& item : best) {
            if (item.objectID == 8) finalHazards.push_back(
                static_cast<int>(std::round((item.position.x - 150.f) / 30.f))
            );
        }
        std::sort(finalHazards.begin(), finalHazards.end());
        std::vector<std::vector<int>> finalGroups;
        for (int block : finalHazards) {
            if (finalGroups.empty() || block - finalGroups.back().back() > 1)
                finalGroups.push_back({block});
            else finalGroups.back().push_back(block);
        }
        best = refineSectionStructureHeights(std::move(best), finalGroups, rng);
        // Finally, test whole-feature silhouette replacements in the weakest
        // refinable section. Keep the original unless a variant scores better.
        best = rebuildWeakSectionFeature(std::move(best), finalGroups);
        // Finish with whole-section alternatives: retain a rebuilt section only
        // when it improves the score of the complete level.
        best = rebuildWeakSection(std::move(best), finalGroups, rng);
        return best;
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
                fmt::format("Generated {} objects. The builder compared 48 candidate layouts and selected one using automatic pacing and section-coverage scoring. The level includes varied hazard groups, raised block formations, and creator-profile pacing. Visual theming remains limited, and the result is not physics-validated. Each object is a separate editor action; use Undo once per object to reverse it.", added)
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
                "Featured Coach compares 48 original layouts and picks its highest-scoring design. It includes varied hazards, platforms, and style-based pacing.\n\n"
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
