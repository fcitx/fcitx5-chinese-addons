/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */
#ifndef _PINYIN_SPELLHINT_H_
#define _PINYIN_SPELLHINT_H_

#include <libime/core/lattice.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fcitx {

/**
 * Two-stage English spell hint planning and filtering for Pinyin / Shuangpin:
 *
 * 1. Planning (before calling ISpell): inspect the unselected input, its raw
 *    segmentation, and (for Shuangpin) the top libime decoding result to decide
 *    whether to query ISpell at all, how many candidates to keep, and how
 *    strictly to match them.
 * 2. Post-filtering (after ISpell returns): filter candidates according to the
 *    planned SpellMatchMode, keep exact matches from being truncated, cap to
 *    plan.limit, and inject raw input for mixed-case words.
 */

/// Strictness level applied when filtering ISpell results against rawInput.
enum class SpellMatchMode {
    /// Do not query ISpell.
    None,
    /// Keep only case-insensitive exact matches of rawInput.
    ExactOnly,
    /// Keep case-insensitive exact or prefix matches (drop edit-distance hits).
    ExactOrPrefix,
    /// Keep all ISpell suggestions, including fuzzy edit-distance corrections.
    AllowFuzzy,
};

struct SpellHintPlan {
    /// Whether rawInput contains uppercase ASCII letters (places English
    /// first).
    bool hasUpper = false;
    /// Maximum number of spell candidates to expose after filtering.
    int limit = 0;
    SpellMatchMode mode = SpellMatchMode::None;

    bool enabled() const { return limit > 0 && mode != SpellMatchMode::None; }
    /// Candidate count to request from ISpell (may exceed limit when filtering
    /// to ExactOnly / ExactOrPrefix so exact matches aren't crowded out).
    int fetchLimit() const;
};

/// Plan English spell hints for full Pinyin using the segment-weight heuristic
/// (invalid i/u/v starts and short segments add weight; full syllables
/// subtract).
SpellHintPlan pinyinSpellHintPlan(std::string_view parsedPy);

/**
 * Plan English spell hints for Shuangpin.
 *
 * Because ~70% of 2-letter pairs are valid Shuangpin syllables, segment lengths
 * alone both miss even-length English words (e.g. "code", "config") and falsely
 * trigger on odd-length Chinese typing prefixes. This planner instead combines:
 *   - Fast checks: uppercase always triggers (AllowFuzzy); single letters,
 *     non-ASCII-alpha keys (e.g. ';' in MS/Ziguang or '\''), and very long
 *     valid-Shuangpin sentences are skipped.
 *   - Structural signals: raw ASCII fallback nodes in bestCandidate or
 *     interior / multiple single-letter splits indicate invalid Shuangpin and
 *     always trigger at least ExactOrPrefix (or ExactOnly at length 2), even
 *     when PartialSp is enabled.
 *   - Cursor alignment: nodes strictly past rawInput and trailing raw fallback
 *     nodes extending past rawInput (e.g. Xiaohe "nib|l") are excluded from
 *     lattice scoring so post-cursor text cannot leak into prefix planning,
 *     while cursor-split inputs still receive spell hints like full Pinyin.
 *   - Chinese LM plausibility (lmPerChar): subtract the public per-node
 *     dictionary/partial cost (LatticeNode::cost()) from the prefix path score
 *     (lastNode->score()) and divide by decoded character count, yielding a
 *     pure per-character log10 probability that stays consistent across odd
 *     and even Chinese prefixes without depending on libime's internal
 *     partial-syllable penalty values.
 *
 * Results map into three tiers:
 *   - Tier 3 (AllowFuzzy): raw fallback or very low lmPerChar -> typo fixes.
 *   - Tier 2 (ExactOrPrefix): invalid Shuangpin or low lmPerChar -> prefixes.
 *   - Tier 1 (ExactOnly): borderline lmPerChar (or invalid 2-letter SP).
 */
SpellHintPlan
shuangpinSpellHintPlan(std::string_view rawInput, std::string_view parsedPy,
                       const libime::SentenceResult &bestCandidate);

/// Filter and cap ISpell results in-place according to plan.mode / plan.limit,
/// preserving exact matches on truncation and adding verbatim rawInput for
/// mixed-case input.
void filterSpellHintResults(
    std::vector<std::pair<std::string, std::string>> &results,
    std::string_view rawInput, const SpellHintPlan &plan);

} // namespace fcitx

#endif // _PINYIN_SPELLHINT_H_
