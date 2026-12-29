/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */
#include "spellhint.h"
#include "spell_public.h"
#include <algorithm>
#include <cstddef>
#include <fcitx-utils/charutils.h>
#include <fcitx-utils/stringutils.h>
#include <fcitx-utils/utf8.h>
#include <libime/pinyin/pinyindecoder.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fcitx {

namespace {

constexpr SpellHintOptions kAllowFuzzyOptions{SpellHintOption::NoInflection};
constexpr SpellHintOptions kExactOrPrefixOptions{
    SpellHintOption::NoInflection, SpellHintOption::ExactOrPrefix};
constexpr SpellHintOptions kExactOnlyOptions{SpellHintOption::NoInflection,
                                             SpellHintOption::ExactOnly};

bool asciiEqualIgnoreCase(std::string_view lhs, std::string_view rhs) {
    return std::ranges::equal(lhs, rhs, [](char a, char b) {
        return charutils::tolower(a) == charutils::tolower(b);
    });
}

SpellHintPlan uppercaseSpellHintPlan(size_t numSegs) {
    // Scale uppercase suggestions (~0.6 per segment, at least 1).
    constexpr int invalidWeight = 6;
    return {.hasUpper = true,
            .limit = std::max<int>(
                1, static_cast<int>(((invalidWeight * numSegs) + 7) / 10)),
            .options = kAllowFuzzyOptions};
}

struct LatticeStats {
    float lmPerChar = 0.0F;
    size_t charCount = 0;
    bool hasRawFallback = false;
    bool valid = false;
};

// Subtract each node's dictionary/partial cost (LatticeNode::cost()) from
// the cumulative path score (lastNode->score(), which excludes EOS) and
// average per decoded character. This yields pure per-character log10
// language-model probability without depending on libime's internal
// partial-syllable penalty constants.
//
// Stop before nodes entirely past rawInput, or a trailing raw fallback node
// that only extends past rawInput because the cursor split a syllable (e.g.
// Xiaohe "nib|l").
LatticeStats computeLatticeStats(std::string_view rawInput,
                                 const libime::SentenceResult &bestCandidate) {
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
    return {
        .lmPerChar =
            (lastNode->score() - costSum) / static_cast<float>(charCount),
        .charCount = charCount,
        .hasRawFallback = hasRawFallback,
        .valid = true,
    };
}

} // namespace

SpellHintPlan pinyinSpellHintPlan(std::string_view rawInput,
                                  std::string_view parsedPy,
                                  const libime::SentenceResult &bestCandidate) {
    if (rawInput.empty()) {
        return {};
    }

    size_t numSegs = 0;
    size_t numInvalidStart = 0;
    size_t numFullSyllable = 0;
    bool hasInteriorConsonant = false;
    bool prevConsonantOnly = false;
    for (const std::string_view py : stringutils::splitView(parsedPy, " ")) {
        if (prevConsonantOnly) {
            hasInteriorConsonant = true;
        }
        ++numSegs;
        if (py == "ng") {
            ++numFullSyllable;
            prevConsonantOnly = false;
            continue;
        }
        const char firstChr = py[0];
        if (firstChr == 'i' || firstChr == 'u' || firstChr == 'v') {
            ++numInvalidStart;
        }
        // Include 'v' (ü in "lv"/"nv"/"lve"/"nve") as a vowel; standalone 'v'
        // is already flagged via numInvalidStart above.
        if (py.find_first_of("aeiouv") != std::string_view::npos) {
            ++numFullSyllable;
            prevConsonantOnly = false;
        } else {
            prevConsonantOnly = true;
        }
    }

    if (std::ranges::any_of(rawInput, charutils::isupper)) {
        return uppercaseSpellHintPlan(numSegs);
    }

    // Exclude non-English keys such as '\'' separators.
    if (!std::ranges::all_of(rawInput, charutils::islower)) {
        return {};
    }

    const auto stats = computeLatticeStats(rawInput, bestCandidate);
    if (!stats.valid) {
        return {};
    }

    const size_t length = rawInput.size();
    const bool hasInvalidStart = numInvalidStart > 0;
    // Vowel syllables mixed with interior consonant-only segments (e.g.
    // "d o c ke r", "te s t", "a p p le") are rare in normal Chinese full
    // Pinyin (~0.25%) and pure Jianpin, but cover ~78% of English words.
    const bool hasMixedConsonant = numFullSyllable >= 1 && hasInteriorConsonant;
    const bool isInvalidPy =
        stats.hasRawFallback || hasInvalidStart || hasMixedConsonant;

    if (length == 2) {
        // At length 2, do not use hasMixedConsonant because prefixes like
        // "do"/"go"/"to"/"so" (for "dong"/"gong"/"tong"/"song") split as
        // consonant + "o".
        if (stats.hasRawFallback || hasInvalidStart) {
            return {
                .hasUpper = false, .limit = 1, .options = kExactOnlyOptions};
        }
        return {};
    }

    // Single valid Mandarin syllables (e.g. "hao", "shang", "sheng", "cha")
    // decode as one character with low unigram LM score and frequently collide
    // with English prefixes or Pinyin loanwords in en_dict. Skip them just as
    // Shuangpin skips single valid 2-key syllables.
    if (stats.charCount == 1 && !isInvalidPy) {
        return {};
    }

    // Avoid running slow fuzzy spell lookup on very long valid-Pinyin inputs,
    // which are almost always Chinese sentences rather than an English word.
    constexpr size_t maxValidPySpellLength = 16;
    if (length > maxValidPySpellLength && !isInvalidPy) {
        return {};
    }

    // Per-character log10 LM thresholds (more negative = less plausible as
    // Chinese):
    // - Pure Chinese Jianpin does not set isInvalidPy, so invalid-Pinyin
    //   inputs (i/u/v starts or mixed interior consonant clusters) can use a
    //   milder fuzzy threshold (-2.30) to preserve English typo correction.
    // - ExactOnly stays just below the ~-2.38 floor of common 2-char Chinese
    //   words (e.g. "tade", "taotai", "biding") while keeping fast exact lookup
    //   for English words that happen to parse as valid Pinyin.
    constexpr float fuzzyInvalidPyLmPerChar = -2.30F;
    constexpr float fuzzyValidPyLmPerChar = -4.20F;
    constexpr float prefixLmPerChar = -3.00F;
    constexpr float exactLmPerChar = -2.40F;

    // Tier 3: Strong non-Chinese evidence -> allow fuzzy typo corrections.
    // Longer (5+) invalid-Pinyin inputs always allow fuzzy correction because
    // libime's Jianpin expansion can assemble plausible Chinese phrases out of
    // English typos (e.g. "wordl" -> "wo r d l", "shoudl" -> "shou d l"),
    // whereas Chinese Jianpin hits on isInvalidPy are 3..4 letters.
    constexpr size_t invalidPyFuzzyMinLength = 5;
    if (stats.hasRawFallback ||
        (isInvalidPy && (stats.lmPerChar < fuzzyInvalidPyLmPerChar ||
                         length >= invalidPyFuzzyMinLength)) ||
        stats.lmPerChar < fuzzyValidPyLmPerChar) {
        constexpr size_t multiCandidateLength = 6;
        const int limit = (length >= multiCandidateLength &&
                           (numInvalidStart >= 2 || hasMixedConsonant ||
                            stats.hasRawFallback))
                              ? 3
                              : 2;
        return {
            .hasUpper = false, .limit = limit, .options = kAllowFuzzyOptions};
    }

    // Tier 2: Invalid Pinyin or low Chinese LM score -> exact or prefix.
    if (isInvalidPy || stats.lmPerChar < prefixLmPerChar) {
        const int limit = (length >= 4 || isInvalidPy) ? 2 : 1;
        return {.hasUpper = false,
                .limit = limit,
                .options = kExactOrPrefixOptions};
    }

    // Tier 1: Borderline Chinese LM score, or short vowel-less consonant runs
    // (covers tech acronyms like "ssh", "xml", "html", "http", "https" and
    // words like "try"/"why" while keeping Chinese Jianpin free of fuzzy hits)
    // -> exact English match only.
    constexpr size_t maxPureConsonantLength = 6;
    if (stats.lmPerChar < exactLmPerChar ||
        (numFullSyllable == 0 && length <= maxPureConsonantLength)) {
        return {.hasUpper = false, .limit = 1, .options = kExactOnlyOptions};
    }

    return {};
}

SpellHintPlan
shuangpinSpellHintPlan(std::string_view rawInput, std::string_view parsedPy,
                       const libime::SentenceResult &bestCandidate,
                       bool partialSp) {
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
        return uppercaseSpellHintPlan(numSegs);
    }

    // Exclude non-English keys such as ';' (MS/Ziguang -ing) and '\''.
    if (!std::ranges::all_of(rawInput, charutils::islower)) {
        return {};
    }

    const auto stats = computeLatticeStats(rawInput, bestCandidate);
    if (!stats.valid) {
        return {};
    }

    const size_t length = rawInput.size();
    const bool isInvalidSp =
        stats.hasRawFallback || hasInteriorSingle || numSingle >= 2;

    if (length == 2) {
        if (isInvalidSp) {
            return {
                .hasUpper = false, .limit = 1, .options = kExactOnlyOptions};
        }
        return {};
    }

    // A single valid Chinese character before the cursor (e.g. Xiaohe "nib|l"
    // after excluding the split raw-fallback tail "bl") only has a unigram LM
    // score, which is much lower than multi-character phrases; skip it just as
    // pinyinSpellHintPlan skips single valid syllables.
    if (stats.charCount == 1 && !isInvalidSp) {
        return {};
    }

    // Avoid running slow fuzzy spell lookup on very long valid-Shuangpin inputs
    // (16+ keys = 8+ Chinese characters), which are almost always Chinese
    // sentences rather than a single English word.
    constexpr size_t maxValidSpSpellLength = 16;
    if (length > maxValidSpSpellLength && !isInvalidSp) {
        return {};
    }

    // Empirically on libime's zh_CN.lm across built-in Shuangpin profiles:
    //   - Real Chinese words/phrases typically score around -1.4 to -2.38 /
    //     char.
    //   - English words parsed as Shuangpin typically score -2.5 to -4.4 / char
    //     (mostly fragmented unrelated single characters).
    //
    // Per-character log10 LM thresholds (more negative = less plausible as
    // Chinese):
    // - Fuzzy (edit-distance typo correction) requires strong non-Chinese
    //   evidence so Chinese inputs don't produce fuzzy hallucinations.
    // - ExactOrPrefix and ExactOnly are enforced inside ISpell without
    //   edit-distance scanning, allowing progressively milder thresholds.
    constexpr float fuzzyInvalidSpLmPerChar = -3.20F;
    constexpr float fuzzyValidSpLmPerChar = -4.20F;
    constexpr float prefixLmPerChar = -3.00F;
    constexpr float exactLmPerChar = -2.40F;

    // Tier 3: Strong non-Chinese evidence -> allow fuzzy typo corrections.
    // When PartialSp is disabled (default), valid Chinese Shuangpin never sets
    // isInvalidSp, so invalid 3+ key inputs can go straight to fuzzy typo
    // correction. When PartialSp is enabled, require low lmPerChar so Shuangpin
    // Jianpin (e.g. "vsgr", "vsgrm") stays free of fuzzy hallucinations.
    if (stats.hasRawFallback ||
        (isInvalidSp &&
         (!partialSp || stats.lmPerChar < fuzzyInvalidSpLmPerChar)) ||
        stats.lmPerChar < fuzzyValidSpLmPerChar) {
        // Show up to 3 suggestions for longer inputs with multiple invalid
        // segments or raw fallback; otherwise 2 to leave room for Chinese.
        constexpr size_t multiCandidateLength = 6;
        const int limit = (length >= multiCandidateLength &&
                           (numSingle >= 2 || stats.hasRawFallback))
                              ? 3
                              : 2;
        return {
            .hasUpper = false, .limit = limit, .options = kAllowFuzzyOptions};
    }

    // Tier 2: Invalid Shuangpin or low Chinese LM score -> exact or prefix.
    if (isInvalidSp || stats.lmPerChar < prefixLmPerChar) {
        // Keep 1 candidate for 3-key valid prefixes to avoid crowding Chinese
        // candidates; allow 2 for 4+ keys or invalid Shuangpin so completions
        // can appear alongside the exact word.
        const int limit = (length >= 4 || isInvalidSp) ? 2 : 1;
        return {.hasUpper = false,
                .limit = limit,
                .options = kExactOrPrefixOptions};
    }

    // Tier 1: Borderline Chinese LM score -> exact English match only.
    if (stats.lmPerChar < exactLmPerChar) {
        return {.hasUpper = false, .limit = 1, .options = kExactOnlyOptions};
    }

    return {};
}

bool needsExactSpellMatch(
    const std::vector<std::pair<std::string, std::string>> &results,
    std::string_view rawInput, const SpellHintPlan &plan) {
    if (!plan.enabled() || plan.hasUpper ||
        plan.options.test(SpellHintOption::NoPrefix) ||
        results.size() < static_cast<size_t>(plan.limit)) {
        return false;
    }
    return std::ranges::none_of(results, [rawInput](const auto &result) {
        return asciiEqualIgnoreCase(result.second, rawInput);
    });
}

void finalizeSpellHintResults(
    std::vector<std::pair<std::string, std::string>> &results,
    std::string_view rawInput, const SpellHintPlan &plan,
    const std::vector<std::pair<std::string, std::string>> &exactMatch) {
    if (!exactMatch.empty() && !results.empty() &&
        std::ranges::none_of(results, [&exactMatch](const auto &result) {
            return result.second == exactMatch[0].second;
        })) {
        results.back() = exactMatch[0];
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
