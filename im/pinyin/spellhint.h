/*
 * SPDX-FileCopyrightText: 2026-2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */
#ifndef _PINYIN_SPELLHINT_H_
#define _PINYIN_SPELLHINT_H_

#include "spell_public.h"
#include <libime/core/lattice.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fcitx {

/**
 * Two-stage English spell hint planning and post-processing for Pinyin /
 * Shuangpin:
 *
 * 1. Planning (before calling ISpell): inspect the unselected input, its raw
 *    segmentation, and the top libime decoding result to decide whether to
 *    query ISpell at all, how many candidates to expose, and which
 *    SpellHintOptions (ExactOnly / ExactOrPrefix / fuzzy) to pass to
 *    ISpell::hintWithOptions.
 * 2. Post-processing (after ISpell returns): when a prefix/fuzzy query fills
 *    plan.limit without returning an exact match, run a fast ExactOnly lookup
 *    so higher-frequency completions (e.g. "different", "report", "model")
 *    cannot crowd out exact words ("diff", "repo", "mode"), and inject raw
 *    input for mixed-case words.
 */

struct SpellHintPlan {
    /// Whether rawInput contains uppercase ASCII letters (places English
    /// first).
    bool hasUpper = false;
    /// Maximum number of spell candidates to request and expose.
    int limit = 0;
    /// Options passed to ISpell::hintWithOptions.
    SpellHintOptions options = SpellHintOption::NoInflection;

    bool enabled() const { return limit > 0; }
};

/**
 * Plan English spell hints for full Pinyin.
 *
 * Combines fast checks, Pinyin structural signals, and pure per-character
 * libime LM plausibility (lmPerChar, same computation and cursor-alignment
 * rules as shuangpinSpellHintPlan):
 *   - Fast checks: uppercase always triggers (fuzzy); single letters,
 *     non-ASCII-alpha keys (including '\'' separators), single valid Mandarin
 *     syllables (charCount == 1), and very long valid-Pinyin sentences are
 *     skipped.
 *   - Structural signals: raw ASCII fallback nodes, invalid 'i'/'u'/'v'
 *     segment starts, or vowel syllables mixed with interior consonant-only
 *     segments (e.g. "d o c ke r", "te s t") indicate non-Pinyin input and
 *     trigger at least ExactOrPrefix (or ExactOnly at length 2 for raw
 *     fallback / 'i'/'u'/'v' starts).
 *   - Pure consonant segments (length 3..6, e.g. Chinese Jianpin "bzd"/"wsm"
 *     or English acronyms "ssh"/"xml"/"html"/"http") fall back to ExactOnly
 *     so tech acronyms still match while Chinese Jianpin stays free of fuzzy
 *     hallucinations.
 *   - Results map into three ISpell option tiers (fuzzy / ExactOrPrefix /
 *     ExactOnly) enforced directly by SpellProvider::Custom. Longer (5+)
 *     invalid-Pinyin inputs always allow fuzzy typo correction so English typos
 *     like "wordl"/"shoudl" aren't suppressed by Jianpin-expanded Chinese
 *     phrases, while 3..4-letter Chinese Jianpin stays protected.
 */
SpellHintPlan pinyinSpellHintPlan(std::string_view rawInput,
                                  std::string_view parsedPy,
                                  const libime::SentenceResult &bestCandidate);

/**
 * Plan English spell hints for Shuangpin.
 *
 * Because ~70% of 2-letter pairs are valid Shuangpin syllables, segment lengths
 * alone both miss even-length English words (e.g. "code", "config") and falsely
 * trigger on odd-length Chinese typing prefixes. This planner instead combines:
 *   - Fast checks: uppercase always triggers (fuzzy); single letters,
 *     non-ASCII-alpha keys (e.g. ';' in MS/Ziguang or '\''), and very long
 *     valid-Shuangpin sentences are skipped.
 *   - Structural signals: raw ASCII fallback nodes in bestCandidate or
 *     interior / multiple single-letter splits indicate invalid Shuangpin and
 *     always trigger at least ExactOrPrefix (or ExactOnly at length 2), even
 *     when PartialSp is enabled. When PartialSp is disabled (default), invalid
 *     Shuangpin (length >= 3) goes directly to fuzzy typo correction; when
 *     PartialSp is enabled, fuzzy still requires low lmPerChar so Shuangpin
 *     Jianpin stays free of fuzzy hallucinations.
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
 * Results map into three ISpell option tiers enforced directly by
 * SpellProvider::Custom:
 *   - Tier 3 (fuzzy): raw fallback, invalid Shuangpin (when PartialSp is off
 *     or lmPerChar is low), or very low lmPerChar -> typo fixes.
 *   - Tier 2 (ExactOrPrefix): invalid Shuangpin (PartialSp on) or low
 *     lmPerChar -> prefixes.
 *   - Tier 1 (ExactOnly): borderline lmPerChar (or invalid 2-letter SP).
 */
SpellHintPlan
shuangpinSpellHintPlan(std::string_view rawInput, std::string_view parsedPy,
                       const libime::SentenceResult &bestCandidate,
                       bool partialSp = false);

/// Whether a non-ExactOnly query filled plan.limit without containing a
/// case-insensitive exact match, so an ExactOnly lookup should check for one.
bool needsExactSpellMatch(
    const std::vector<std::pair<std::string, std::string>> &results,
    std::string_view rawInput, const SpellHintPlan &plan);

/// Post-process ISpell results in-place: merge an optional ExactOnly match
/// into the last slot (if not already present) and add verbatim rawInput for
/// mixed-case input.
void finalizeSpellHintResults(
    std::vector<std::pair<std::string, std::string>> &results,
    std::string_view rawInput, const SpellHintPlan &plan,
    const std::vector<std::pair<std::string, std::string>> &exactMatch = {});

} // namespace fcitx

#endif // _PINYIN_SPELLHINT_H_
