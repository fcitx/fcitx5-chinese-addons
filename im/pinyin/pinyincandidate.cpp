/*
 * SPDX-FileCopyrightText: 2024-2024 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */

#include "pinyincandidate.h"
#include "../../modules/cloudpinyin/cloudpinyin_public.h"
#include "pinyin.h"
#include "pinyinhelper_public.h"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <fcitx-utils/event.h>
#include <fcitx-utils/eventloopinterface.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/candidateaction.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/text.h>
#include <fcitx/userinterface.h>
#include <format>
#include <libime/core/historybigram.h>
#include <libime/core/lattice.h>
#include <libime/pinyin/pinyincontext.h>
#include <libime/pinyin/pinyindecoder.h>
#include <libime/pinyin/pinyinencoder.h>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fcitx {

namespace {

bool isSinglePinyin(const libime::PinyinContext &context, size_t idx) {
    if (idx >= context.candidatesToCursor().size()) {
        return false;
    }
    const auto &result = context.candidatesToCursor()[idx];
    size_t totalSize = 0;
    for (const auto &node : result.sentence()) {
        totalSize +=
            node->as<libime::PinyinLatticeNode>().encodedPinyin().size();
        if (totalSize > 2) {
            return false;
        }
    }
    return totalSize == 2;
}

} // namespace

PinyinPredictCandidateWord::PinyinPredictCandidateWord(PinyinEngine *engine,
                                                       std::string word)
    : CandidateWord(Text(word)), engine_(engine), word_(std::move(word)) {}

void PinyinPredictCandidateWord::select(InputContext *inputContext) const {
    inputContext->commitString(word_);
    auto *state = inputContext->propertyFor(&engine_->factory());
    if (!state->predictWords_) {
        state->predictWords_.emplace();
    }
    auto &predictWords = *state->predictWords_;
    predictWords.push_back({word_, ""});
    // Max history size.
    constexpr size_t maxHistorySize = 5;
    if (predictWords.size() > maxHistorySize) {
        predictWords.erase(predictWords.begin(), predictWords.begin() +
                                                     predictWords.size() -
                                                     maxHistorySize);
    }
    engine_->updatePredict(inputContext);
}

PinyinPredictDictCandidateWord::PinyinPredictDictCandidateWord(
    PinyinEngine *engine, std::string word)
    : CandidateWord(Text(word)), engine_(engine), word_(std::move(word)) {}

void PinyinPredictDictCandidateWord::select(InputContext *inputContext) const {
    inputContext->commitString(word_);
    auto *state = inputContext->propertyFor(&engine_->factory());
    if (!state->predictWords_) {
        state->predictWords_.emplace();
    }
    // Append to last word, instead of push back.
    if (!state->predictWords_->empty()) {
        state->predictWords_->back().first.append(word_);
        state->predictWords_->back().second.clear();
    }
    engine_->updatePredict(inputContext);
}

InsertableAsCustomPhraseInterface::~InsertableAsCustomPhraseInterface() =
    default;

PinyinCandidateIndexInterface::~PinyinCandidateIndexInterface() = default;

PinyinAbstractCandidateWord::PinyinAbstractCandidateWord(size_t selectLength,
                                                         CandidateOrder order)
    : selectLength_(selectLength), order_(std::move(order)) {}

PinyinAbstractCandidateWord::~PinyinAbstractCandidateWord() = default;

StrokeCandidateWord::StrokeCandidateWord(PinyinEngine *engine, std::string hz,
                                         const std::string &py,
                                         size_t selectLength,
                                         CandidateOrder order)
    : PinyinAbstractCandidateWord(selectLength, order), engine_(engine),
      hz_(std::move(hz)) {
    setText(Text(hz_));
    if (!py.empty()) {
        setComment(Text(std::format("({})", py)));
    }
}

void StrokeCandidateWord::select(InputContext *inputContext) const {
    inputContext->commitString(hz_);
    engine_->doReset(inputContext);
}

CustomPhraseCandidateWord::CustomPhraseCandidateWord(
    PinyinEngine *engine, size_t selectLength, CandidateOrder order,
    std::string value, std::string customPhraseString)
    : PinyinAbstractCandidateWord(selectLength, order), engine_(engine),
      customPhraseString_(std::move(customPhraseString)) {
    setText(Text(std::move(value)));
}

void CustomPhraseCandidateWord::select(InputContext *inputContext) const {
    auto *state = inputContext->propertyFor(&engine_->factory());
    auto &context = state->context_;
    context.selectCustom(selectLength_, text().toString());
    engine_->updateUI(inputContext);
}

PinyinPunctuationCandidateWord::PinyinPunctuationCandidateWord(
    const PinyinEngine *engine, std::string word, bool isHalf)
    : engine_(engine), word_(std::move(word)) {
    setText(Text(word_));
    if (isHalf) {
        setComment(Text(_("(Half)")));
    }
}

void PinyinPunctuationCandidateWord::select(InputContext *inputContext) const {
    inputContext->commitString(word_);
    engine_->doReset(inputContext);
}

ForgetCandidateWord::ForgetCandidateWord(PinyinEngine *engine, Text text,
                                         size_t index)
    : engine_(engine), index_(index) {
    setText(std::move(text));
}

void ForgetCandidateWord::select(InputContext *inputContext) const {
    engine_->forgetCandidate(inputContext, index_);
}

LuaCandidateWord::LuaCandidateWord(PinyinEngine *engine, size_t selectLength,
                                   std::string word)
    : engine_(engine), selectLength_(selectLength), word_(std::move(word)) {
    setText(Text(word_));
}

void LuaCandidateWord::select(InputContext *inputContext) const {
    auto *state = inputContext->propertyFor(&engine_->factory());
    auto segmentLength =
        state->context_.size() - state->context_.selectedLength();
    segmentLength = std::min(segmentLength, selectLength_);
    state->context_.selectCustom(segmentLength, word_);
    engine_->updateUI(inputContext);
}

SymbolCandidateWord::SymbolCandidateWord(PinyinEngine *engine,
                                         std::string symbol,
                                         std::string encodedPinyin,
                                         size_t selectLength, bool isFull,
                                         int pinyinCandidateIndex)
    : engine_(engine), symbol_(std::move(symbol)),
      candidateSegmentLength_(selectLength), isFull_(isFull),
      encodedPinyin_(std::move(encodedPinyin)),
      pinyinCandidateIndex_(pinyinCandidateIndex) {
    setText(Text(symbol_));
}

std::string SymbolCandidateWord::customPhraseString() const {
    if (isFull_) {
        return symbol_;
    }
    return "";
}

void SymbolCandidateWord::select(InputContext *inputContext) const {
    auto *state = inputContext->propertyFor(&engine_->factory());
    auto segmentLength =
        state->context_.size() - state->context_.selectedLength();
    segmentLength = std::min(segmentLength, candidateSegmentLength_);
    state->context_.selectCustom(segmentLength, symbol_, encodedPinyin_);
    engine_->updateUI(inputContext);
}

SpellCandidateWord::SpellCandidateWord(PinyinEngine *engine, std::string word,
                                       size_t inputLength, CandidateOrder order)
    : PinyinAbstractCandidateWord(inputLength, order), engine_(engine),
      word_(std::move(word)) {
    setText(Text(word_));
}

void SpellCandidateWord::select(InputContext *inputContext) const {
    auto *state = inputContext->propertyFor(&engine_->factory());
    auto &context = state->context_;
    context.selectCustom(selectLength_, word_);
    engine_->updateUI(inputContext);
}

PinyinCandidateWord::PinyinCandidateWord(PinyinEngine *engine,
                                         InputContext *inputContext, Text text,
                                         size_t selectLength, size_t idx,
                                         CandidateOrder order)
    : PinyinAbstractCandidateWord(selectLength, order), engine_(engine),
      inputContext_(inputContext), idx_(idx) {
    setText(std::move(text));
}

void PinyinCandidateWord::select(InputContext *inputContext) const {
    if (inputContext != inputContext_) {
        return;
    }
    auto *state = inputContext->propertyFor(&engine_->factory());
    auto &context = state->context_;
    if (idx_ >= context.candidatesToCursor().size()) {
        return;
    }
    context.selectCandidatesToCursor(idx_);
    engine_->updateUI(inputContext);
}

std::string PinyinCandidateWord::customPhraseString() const {
    auto *state = inputContext_->propertyFor(&engine_->factory());
    auto &context = state->context_;
    if (idx_ >= context.candidatesToCursor().size()) {
        return "";
    }
    const auto candidatePyLength =
        context.candidatesToCursor()[idx_].sentence().back()->to()->index();
    const auto selectedLength = state->context_.selectedLength();
    const auto currentSearch = (state->context_.cursor() == selectedLength)
                                   ? state->context_.size()
                                   : state->context_.cursor();
    if (currentSearch == candidatePyLength + selectedLength) {
        return text().toString();
    }
    return "";
}

void PinyinCandidateWord::setPinyinInComment() {
    auto *state = inputContext_->propertyFor(&engine_->factory());
    auto &context = state->context_;
    if (idx_ >= context.candidatesToCursor().size()) {
        return;
    }
    const auto &result = context.candidatesToCursor()[idx_];
    auto fullPinyin = context.candidateFullPinyin(result);
    if (!fullPinyin.empty()) {
        setComment(Text(std::format("({})", fullPinyin)));
    }
}

CustomCloudPinyinCandidateWord::CustomCloudPinyinCandidateWord(
    PinyinEngine *engine, const std::string &queryPinyin,
    const std::string &fullPinyin, const std::string &input,
    const std::string &selectedSentence, const std::string &first,
    InputContext *inputContext, CloudPinyinSelectedCallback callback,
    CandidateOrder order)
    : CloudPinyinCandidateWord(engine->cloudpinyin(), queryPinyin, fullPinyin,
                               input, selectedSentence,
                               *engine->config().keepCloudPinyinPlaceHolder,
                               first, inputContext, std::move(callback)),
      PinyinAbstractCandidateWord(input.size(), order) {
    if (filled() || !*engine->config().cloudPinyinAnimation) {
        return;
    }
    setText(Text(std::string(ProgerssString[tick_])));
    // This should be high accuracy since it's per 120ms.
    timeEvent_ = engine->instance()->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, now(CLOCK_MONOTONIC) + TickPeriod, 1000,
        [this, ref = this->watch()](EventSourceTime *, uint64_t time) {
            if (!ref.isValid()) {
                return true;
            }
            if (filled()) {
                timeEvent_.reset();
                return true;
            }
            tick_ = (time / TickPeriod) % ProgerssString.size();
            setText(Text(std::string(ProgerssString[tick_])));
            this->inputContext()->updateUserInterface(
                UserInterfaceComponent::InputPanel);
            timeEvent_->setTime(timeEvent_->time() + TickPeriod);
            timeEvent_->setOneShot();
            return true;
        });
}

void CustomCloudPinyinCandidateWord::select(InputContext *inputContext) const {
    if ((!filled() || word().empty()) && order() == 0) {
        auto candidateList = inputContext->inputPanel().candidateList();
        for (int i = 0; i < candidateList->size(); i++) {
            if (&candidateList->candidate(i) != this) {
                candidateList->candidate(i).select(inputContext);
                return;
            }
        }
    }
    CloudPinyinCandidateWord::select(inputContext);
}

enum { PINYIN_FORGET, PINYIN_CUSTOMPHRASE, PINYIN_DELETE_CUSTOMPHRASE };

PinyinActionableCandidateList::PinyinActionableCandidateList(
    PinyinEngine *engine, InputContext *inputContext)
    : engine_(engine), inputContext_(inputContext) {}

bool PinyinActionableCandidateList::hasAction(
    const CandidateWord &candidate) const {
    return isPinyinCandidate(candidate) ||
           canBeInsertedAsCustomPhrase(candidate);
}

std::vector<CandidateAction> PinyinActionableCandidateList::candidateActions(
    const CandidateWord &candidate) const {
    std::vector<CandidateAction> result;
    if (isPinyinCandidate(candidate)) {
        CandidateAction action;
        action.setId(PINYIN_FORGET);
        action.setText(_("Forget candidate"));
        result.push_back(std::move(action));
    }
    // If it's not custom phrase, or order is not at the top.
    const auto *customPhrase =
        dynamic_cast<const PinyinAbstractCandidateWord *>(&candidate);
    if (canBeInsertedAsCustomPhrase(candidate) &&
        (!customPhrase || !customPhrase->isCustomPhrase() ||
         customPhrase->order() != 0)) {
        CandidateAction action;
        action.setId(PINYIN_CUSTOMPHRASE);
        action.setText(_("Pin to top as custom phrase"));
        result.push_back(std::move(action));
    }
    if (isCustomPhrase(candidate)) {
        CandidateAction action;
        action.setId(PINYIN_DELETE_CUSTOMPHRASE);
        action.setText(_("Delete from custom phrase"));
        result.push_back(std::move(action));
    }

    return result;
}

void PinyinActionableCandidateList::triggerAction(
    const CandidateWord &candidate, int id) {
    switch (id) {
    case PINYIN_FORGET: {
        if (const auto *pinyinCandidate =
                dynamic_cast<const PinyinCandidateWord *>(&candidate)) {
            engine_->forgetCandidate(inputContext_,
                                     pinyinCandidate->candidateIndex());
        }
    } break;
    case PINYIN_CUSTOMPHRASE: {
        if (const auto *insertable =
                dynamic_cast<const InsertableAsCustomPhraseInterface *>(
                    &candidate)) {
            auto customPhraseString = insertable->customPhraseString();
            if (!customPhraseString.empty()) {
                engine_->pinCustomPhrase(inputContext_, customPhraseString);
            }
        }
    } break;
    case PINYIN_DELETE_CUSTOMPHRASE: {
        if (const auto *customPhrase =
                dynamic_cast<const PinyinAbstractCandidateWord *>(&candidate);
            customPhrase && customPhrase->isCustomPhrase()) {
            if (const auto *insertable =
                    dynamic_cast<const InsertableAsCustomPhraseInterface *>(
                        &candidate)) {
                auto customPhraseString = insertable->customPhraseString();
                if (!customPhraseString.empty()) {
                    engine_->deleteCustomPhrase(inputContext_,
                                                customPhraseString);
                }
            }
        }
    } break;
    default:
        break;
    }
}

PinyinTabbedCandidateList::PinyinTabbedCandidateList(
    PinyinEngine *engine, InputContext *inputContext,
    CommonCandidateList *candidateList, bool singleCharFilter)
    : engine_(engine), inputContext_(inputContext),
      candidateList_(candidateList), checkedSingleAction_(singleCharFilter) {}

std::span<const CandidateAction> PinyinTabbedCandidateList::strokeActions() {
    static const std::vector<CandidateAction> actions = []() {
        std::vector<CandidateAction> result;
        result.emplace_back();
        result.back().setId(STROKE_SUB_ACTION_H);
        result.back().setText("一");
        result.emplace_back();
        result.back().setId(STROKE_SUB_ACTION_S);
        result.back().setText("丨");
        result.emplace_back();
        result.back().setId(STROKE_SUB_ACTION_P);
        result.back().setText("ノ");
        result.emplace_back();
        result.back().setId(STROKE_SUB_ACTION_N);
        result.back().setText("㇏");
        result.emplace_back();
        result.back().setId(STROKE_SUB_ACTION_Z);
        result.back().setText("𠃍");
        result.emplace_back();
        result.back().setId(SEPARATOR_ACTION);
        result.back().setSeparator(true);
        result.emplace_back();
        result.back().setId(STROKE_SUB_ACTION_RETURN);
        result.back().setText("返回");
        return result;
    }();
    return actions;
}

std::span<const CandidateAction> PinyinTabbedCandidateList::tabActions() {
    if (inStrokeFilterMode()) {
        return strokeActions();
    }
    if (!actions_) {
        buildTabActions();
    }
    return *actions_;
}

void PinyinTabbedCandidateList::buildTabActions() {
    if (actions_) {
        return;
    }
    std::vector<CandidateAction> actions;
    candidatePinyins_.clear();

    if (!candidateList_) {
        actions_ = std::move(actions);
        return;
    }

    auto *state = inputContext_->propertyFor(&engine_->factory());
    const auto &context = state->context_;
    candidatePinyins_ = context.candidatePinyins();

    for (size_t i = 0; i < candidatePinyins_.size(); ++i) {
        const auto &[_, syllable] = candidatePinyins_[i];
        CandidateAction action;
        action.setId(static_cast<int>(i));
        action.setText(libime::PinyinEncoder::initialFinalToPinyinString(
            syllable.initial(), syllable.final()));
        actions.push_back(std::move(action));
    }

    CandidateAction separator;
    separator.setId(SEPARATOR_ACTION);
    separator.setSeparator(true);

    if (!actions.empty()) {
        actions.push_back(separator);
    }

    CandidateAction action;
    action.setId(SINGLE_ACTION);
    action.setText("单字");
    action.setCheckable(true);
    action.setChecked(checkedSingleAction_);
    actions.push_back(std::move(action));

    actions.push_back(std::move(separator));

    CandidateAction stroke;
    stroke.setId(STROKE_ACTION);
    stroke.setText("笔画");
    actions.push_back(std::move(stroke));

    actions_ = std::move(actions);
}

void PinyinTabbedCandidateList::triggerTabAction(int id) {

    auto currentCandidateList = inputContext_->inputPanel().candidateList();
    if (!currentCandidateList || currentCandidateList.get() != candidateList_) {
        return;
    }

    if (inStrokeFilterMode()) {
        triggerStrokeAction(id);
    } else {
        triggerMainAction(id);
    }
}

void PinyinTabbedCandidateList::triggerStrokeAction(int id) {
    assert(inStrokeFilterMode());

    switch (id) {
    case STROKE_SUB_ACTION_H:
    case STROKE_SUB_ACTION_S:
    case STROKE_SUB_ACTION_P:
    case STROKE_SUB_ACTION_N:
    case STROKE_SUB_ACTION_Z:
        pushStroke(STROKE_SUB_ACTION_H - id + '1');
        break;
    case STROKE_SUB_ACTION_RETURN:
        resetStrokeFilterMode();
        break;
    default:
        return;
    }
}

void PinyinTabbedCandidateList::pushStroke(char stroke) {
    strokeBuffer_.type(stroke);
    engine_->updateFilter(inputContext_);
}

bool PinyinTabbedCandidateList::popStroke() {
    if (strokeBuffer_.backspace()) {
        engine_->updateFilter(inputContext_);
        return true;
    }
    return false;
}

void PinyinTabbedCandidateList::triggerMainAction(int id) {
    if (!actions_) {
        return;
    }
    if (id == STROKE_ACTION) {
        setStrokeFilterMode();
        engine_->updateFilter(inputContext_);
        return;
    }
    if (id == SINGLE_ACTION) {
        checkedSingleAction_ = !checkedSingleAction_;
        if (auto it = std::ranges::find_if(*actions_,
                                           [](const auto &action) {
                                               return action.id() ==
                                                      SINGLE_ACTION;
                                           });
            it != actions_->end()) {
            it->setChecked(checkedSingleAction_);
        }
        engine_->updateFilter(inputContext_);
        return;
    }
    if (id >= 0 && static_cast<size_t>(id) < candidatePinyins_.size()) {
        auto *state = inputContext_->propertyFor(&engine_->factory());
        const auto [inputLength, syllable] = candidatePinyins_[id];
        if (state->context_.pinPinyin(inputLength, syllable)) {
            engine_->updateUI(inputContext_);
        }
    }
}

bool PinyinTabbedCandidateList::filterBySingleChar(
    const CandidateWord &candidate) const {
    if (!checkedSingleAction_) {
        return true;
    }

    const auto *pinyinCandidate =
        dynamic_cast<const PinyinCandidateIndexInterface *>(&candidate);
    if (!pinyinCandidate || pinyinCandidate->candidateIndex() < 0) {
        return false;
    }

    auto *state = inputContext_->propertyFor(&engine_->factory());
    auto &context = state->context_;
    return isSinglePinyin(context, pinyinCandidate->candidateIndex());
}

bool PinyinTabbedCandidateList::filterByStroke(
    const CandidateWord &candidate) const {
    if (!engine_->pinyinhelper()) {
        return true;
    }

    if (!inStrokeFilterMode() || strokeBuffer_.empty()) {
        return true;
    }

    // For stroke candidates, skip if we are doing stroke filter.
    if (dynamic_cast<const StrokeCandidateWord *>(&candidate)) {
        return false;
    }

    auto str = candidate.text().toStringForCommit();
    if (auto length = utf8::lengthValidated(str);
        length != utf8::INVALID_LENGTH && length >= 1) {
        auto charRange = utf8::MakeUTF8CharRange(str);
        for (auto iter = std::begin(charRange), end = std::end(charRange);
             iter != end; ++iter) {
            std::string chr(iter.charRange().first, iter.charRange().second);
            auto stroke = engine_->pinyinhelper()
                              ->call<IPinyinHelper::reverseLookupStroke>(chr);
            if (stroke.starts_with(strokeBuffer_.userInput())) {
                return true;
            }
        }
    }
    return false;
}

bool PinyinTabbedCandidateList::filter(const CandidateWord &candidate) const {
    return filterBySingleChar(candidate) && filterByStroke(candidate);
}

void PinyinTabbedCandidateList::setStrokeFilterMode() {
    strokeBuffer_.clear();
    strokeFilterMode_ = true;
}

void PinyinTabbedCandidateList::resetStrokeFilterMode() {
    strokeBuffer_.clear();
    strokeFilterMode_ = false;
    engine_->updateFilter(inputContext_);
}

} // namespace fcitx
