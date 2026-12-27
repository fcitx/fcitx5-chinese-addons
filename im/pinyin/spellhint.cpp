/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */
#include "spellhint.h"
#include <algorithm>
#include <cstddef>
#include <fcitx-utils/charutils.h>
#include <fcitx-utils/stringutils.h>
#include <fcitx-utils/utf8.h>
#include <iterator>
#include <libime/pinyin/pinyindecoder.h>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fcitx {

namespace {

bool asciiStartsWithIgnoreCase(std::string_view str, std::string_view prefix) {
    if (str.size() < prefix.size()) {
        return false;
    }
    return std::ranges::equal(
        str.substr(0, prefix.size()), prefix, [](char lhs, char rhs) {
            return charutils::tolower(lhs) == charutils::tolower(rhs);
        });
}

bool asciiEqualIgnoreCase(std::string_view lhs, std::string_view rhs) {
    return lhs.size() == rhs.size() && asciiStartsWithIgnoreCase(lhs, rhs);
}

} // namespace

int SpellHintPlan::fetchLimit() const {
    if (!enabled()) {
        return 0;
    }
    // When filtering to exact/prefix matches, fetch at least 3 results because
    // ISpell may rank a more frequent prefix or fuzzy candidate ahead of the
    // exact word (e.g. "mode" -> "model, modern, mode", "vim" -> "him, vim").
    constexpr int minFilteredFetchLimit = 3;
    return (mode == SpellMatchMode::AllowFuzzy)
               ? limit
               : std::max(limit, minFilteredFetchLimit);
}

SpellHintPlan pinyinSpellHintPlan(std::string_view parsedPy) {
    const auto pys = stringutils::split(parsedPy, " ");
    constexpr int fullWeight = -2;
    constexpr int shortWeight = 3;
    constexpr int invalidWeight = 6;
    constexpr int defaultWeight = shortWeight;
    int weight = 0;
    if (std::ranges::any_of(parsedPy, charutils::isupper)) {
        return {
            .hasUpper = true,
            .limit = std::max<int>(
                1, static_cast<int>(((invalidWeight * pys.size()) + 7) / 10)),
            .mode = SpellMatchMode::AllowFuzzy};
    }

    for (const auto &py : pys) {
        if (py == "ng") {
            weight += fullWeight;
        } else {
            const auto firstChr = py[0];
            if (firstChr == '\'') {
                return {};
            }
            if (firstChr == 'i' || firstChr == 'u' || firstChr == 'v') {
                weight += invalidWeight;
            } else if (py.size() <= 2) {
                weight += shortWeight;
            } else if (py.find_first_of("aeiou") != std::string::npos) {
                weight += fullWeight;
            } else {
                weight += defaultWeight;
            }
        }
    }

    if (weight < 0) {
        return {};
    }
    const int limit = (weight + 7) / 10;
    if (limit <= 0) {
        return {};
    }
    return {
        .hasUpper = false, .limit = limit, .mode = SpellMatchMode::AllowFuzzy};
}

SpellHintPlan
shuangpinSpellHintPlan(std::string_view rawInput, std::string_view parsedPy,
                       const libime::SentenceResult &bestCandidate) {
    if (rawInput.empty()) {
        return {};
    }

    size_t numSegs = 0;
    size_t numSingle = 0;
    bool hasInteriorSingle = false;
    bool trailingSingle = false;
    for (const std::string_view py : stringutils::splitView(parsedPy, " ")) {
        if (trailingSingle) {
            hasInteriorSingle = true;
        }
        trailingSingle = (py.size() != 2);
        if (trailingSingle) {
            ++numSingle;
        }
        ++numSegs;
    }

    if (std::ranges::any_of(rawInput, charutils::isupper)) {
        // Match pinyinSpellHintPlan's uppercase scaling (~0.6 suggestions per
        // segment, at least 1).
        constexpr int invalidWeight = 6;
        return {.hasUpper = true,
                .limit = std::max<int>(
                    1, static_cast<int>(((invalidWeight * numSegs) + 7) / 10)),
                .mode = SpellMatchMode::AllowFuzzy};
    }

    // Exclude non-English keys such as ';' (MS/Ziguang -ing) and '\''.
    if (!std::ranges::all_of(rawInput, charutils::islower)) {
        return {};
    }

    const size_t length = rawInput.size();
    if (length < 2 || bestCandidate.sentence().empty()) {
        return {};
    }

    float costSum = 0.0F;
    size_t charCount = 0;
    bool hasRawFallback = false;
    const libime::LatticeNode *lastNode = nullptr;
    for (const auto *node : bestCandidate.sentence()) {
        const bool isRawFallback =
            static_cast<const libime::PinyinLatticeNode *>(node)
                ->encodedPinyin()
                .empty();
        // Stop before nodes entirely past rawInput, or a trailing raw fallback
        // node that only extends past rawInput because the cursor split a
        // 2-key Shuangpin pair (e.g. Xiaohe "nib|l").
        if (node->from()->index() >= length ||
            (node->to()->index() > length && isRawFallback)) {
            break;
        }
        costSum += node->cost();
        charCount += utf8::length(node->word());
        lastNode = node;
        if (isRawFallback) {
            hasRawFallback = true;
        }
    }
    if (!lastNode || charCount == 0) {
        return {};
    }

    const bool isInvalidSp =
        hasRawFallback || hasInteriorSingle || numSingle >= 2;

    if (length == 2) {
        if (isInvalidSp) {
            return {.hasUpper = false,
                    .limit = 1,
                    .mode = SpellMatchMode::ExactOnly};
        }
        return {};
    }

    // Avoid running slow fuzzy spell lookup on very long valid-Shuangpin inputs
    // (16+ keys = 8+ Chinese characters), which are almost always Chinese
    // sentences rather than a single English word.
    constexpr size_t maxValidSpSpellLength = 16;
    if (length > maxValidSpSpellLength && !isInvalidSp) {
        return {};
    }

    // Subtract each node's dictionary/partial cost (LatticeNode::cost()) from
    // the cumulative path score (lastNode->score(), which excludes EOS) and
    // average per decoded character. This yields pure per-character log10
    // language-model probability without hardcoding libime's internal
    // partial-syllable penalty constants.
    //
    // Empirically on libime's zh_CN.lm across built-in Shuangpin profiles:
    //   - Real Chinese words/phrases typically score around -1.4 to -2.4 /
    //   char.
    //   - English words parsed as Shuangpin typically score -3.0 to -4.4 / char
    //     (mostly fragmented unrelated single characters).
    const float lmPerChar =
        (lastNode->score() - costSum) / static_cast<float>(charCount);

    // Per-character log10 LM thresholds (more negative = less plausible as
    // Chinese):
    // - Fuzzy (edit-distance typo correction) requires strong non-Chinese
    //   evidence so Chinese inputs don't produce fuzzy hallucinations.
    // - Prefix completions and exact-only matches use progressively milder
    //   thresholds, since Stage-2 filters out non-matching fuzzy hits.
    constexpr float fuzzyInvalidSpLmPerChar = -3.20F;
    constexpr float fuzzyValidSpLmPerChar = -4.20F;
    constexpr float prefixLmPerChar = -3.00F;
    constexpr float exactLmPerChar = -2.60F;

    // Tier 3: Strong non-Chinese evidence -> allow fuzzy typo corrections.
    if (hasRawFallback ||
        (isInvalidSp && lmPerChar < fuzzyInvalidSpLmPerChar) ||
        lmPerChar < fuzzyValidSpLmPerChar) {
        // Show up to 3 suggestions for longer inputs with multiple invalid
        // segments or raw fallback; otherwise 2 to leave room for Chinese.
        constexpr size_t multiCandidateLength = 6;
        const int limit = (length >= multiCandidateLength &&
                           (numSingle >= 2 || hasRawFallback))
                              ? 3
                              : 2;
        return {.hasUpper = false,
                .limit = limit,
                .mode = SpellMatchMode::AllowFuzzy};
    }

    // Tier 2: Invalid Shuangpin or low Chinese LM score -> exact or prefix.
    if (isInvalidSp || lmPerChar < prefixLmPerChar) {
        // Keep 1 candidate for 3-key valid prefixes to avoid crowding Chinese
        // candidates; allow 2 for 4+ keys or invalid Shuangpin so completions
        // can appear alongside the exact word.
        const int limit = (length >= 4 || isInvalidSp) ? 2 : 1;
        return {.hasUpper = false,
                .limit = limit,
                .mode = SpellMatchMode::ExactOrPrefix};
    }

    // Tier 1: Borderline Chinese LM score -> exact English match only.
    if (lmPerChar < exactLmPerChar) {
        return {
            .hasUpper = false, .limit = 1, .mode = SpellMatchMode::ExactOnly};
    }

    return {};
}

void filterSpellHintResults(
    std::vector<std::pair<std::string, std::string>> &results,
    std::string_view rawInput, const SpellHintPlan &plan) {
    if (plan.mode == SpellMatchMode::ExactOnly) {
        std::erase_if(results, [rawInput](const auto &result) {
            return !asciiEqualIgnoreCase(result.second, rawInput);
        });
    } else if (plan.mode == SpellMatchMode::ExactOrPrefix) {
        std::erase_if(results, [rawInput](const auto &result) {
            return !asciiStartsWithIgnoreCase(result.second, rawInput);
        });
    }

    // Ensure an exact match is not truncated away when capping filtered
    // exact/prefix candidates.
    if (plan.mode == SpellMatchMode::ExactOrPrefix &&
        results.size() > static_cast<size_t>(plan.limit)) {
        auto exactIt =
            std::ranges::find_if(results, [rawInput](const auto &result) {
                return asciiEqualIgnoreCase(result.second, rawInput);
            });
        if (exactIt != results.end() &&
            static_cast<int>(std::distance(results.begin(), exactIt)) >=
                plan.limit) {
            std::iter_swap(exactIt, std::next(results.begin(), plan.limit - 1));
        }
    }
    if (results.size() > static_cast<size_t>(plan.limit)) {
        results.resize(plan.limit);
    }

    // Our hint doesn't work well with mixed case, so, always put a word as is.
    if (plan.hasUpper && !rawInput.empty()) {
        if (std::ranges::none_of(results, [rawInput](const auto &result) {
                return result.second == rawInput;
            })) {
            std::string raw(rawInput);
            if (!charutils::isupper(rawInput[0])) {
                results.emplace(results.begin(), raw, raw);
            } else {
                results.emplace_back(raw, raw);
            }
        }
    }
}

} // namespace fcitx
