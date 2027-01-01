/*
 * SPDX-FileCopyrightText: 2020~2020 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */
#include "testdir.h"
#include "testfrontend_public.h"
#include <algorithm>
#include <cstdint>
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/eventloopinterface.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/macros.h>
#include <fcitx-utils/standardpaths.h>
#include <fcitx-utils/testing.h>
#include <fcitx-utils/textformatflags.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidateaction.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace fcitx;

namespace {

std::unique_ptr<EventSourceTime> endTestEvent;
void testPunctuationPart2(Instance *instance);

int findCandidate(InputContext *ic, std::string_view word) {
    auto candList = ic->inputPanel().candidateList();
    for (int i = 0; i < candList->toBulk()->totalSize(); i++) {
        const auto &candidate = candList->toBulk()->candidateFromAll(i);
        if (candidate.text().toString() == word) {
            return i;
        }
    }
    return -1;
}

int findCandidateOrDie(InputContext *ic, std::string_view word) {
    auto index = findCandidate(ic, word);
    FCITX_ASSERT(index >= 0) << "Failed to find candidate " << word;
    return index;
}

void findAndSelectCandidate(InputContext *ic, std::string_view word) {
    auto candList = ic->inputPanel().candidateList();
    candList->candidate(findCandidateOrDie(ic, word)).select(ic);
}

void sendControlSpace(AddonInstance *testfrontend, InputContext *ic) {
    for (int i = 0; i < 2; i++) {
        testfrontend->call<ITestFrontend::keyEvent>(ic->uuid(),
                                                    Key("Control_L"), false);
        testfrontend->call<ITestFrontend::keyEvent>(
            ic->uuid(), Key("Control+space"), false);
        testfrontend->call<ITestFrontend::keyEvent>(ic->uuid(),
                                                    Key("Control+space"), true);
        testfrontend->call<ITestFrontend::keyEvent>(
            ic->uuid(), Key("Control+Control_L"), true);
        ic->reset();
    }
}

void setup(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin", true);
        FCITX_ASSERT(pinyin);
        auto defaultGroup = instance->inputMethodManager().currentGroup();
        defaultGroup.inputMethodList().clear();
        defaultGroup.inputMethodList().push_back(
            InputMethodGroupItem("keyboard-us"));
        defaultGroup.inputMethodList().push_back(
            InputMethodGroupItem("pinyin"));
        defaultGroup.inputMethodList().push_back(
            InputMethodGroupItem("shuangpin"));
        defaultGroup.setDefaultInputMethod("");
        instance->inputMethodManager().setGroup(std::move(defaultGroup));
    });
}

void testBasic(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin");
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        testfrontend->call<ITestFrontend::pushCommitExpectation>("呵");
        testfrontend->call<ITestFrontend::pushCommitExpectation>("ni");
        testfrontend->call<ITestFrontend::pushCommitExpectation>("ni");
        testfrontend->call<ITestFrontend::pushCommitExpectation>("你hao");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("`"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("z"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("1"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Return"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("KP_Enter"),
                                                    false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        // Make a partial selection, we do search because the data might change.
        findAndSelectCandidate(ic, "你");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Return"), false);

        // Test switch input method.
        testfrontend->call<ITestFrontend::pushCommitExpectation>("nihao");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        sendControlSpace(testfrontend, ic);

        testfrontend->call<ITestFrontend::pushCommitExpectation>("你hao");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        // Make a partial selection, we do search because the data might change.
        findAndSelectCandidate(ic, "你");
        sendControlSpace(testfrontend, ic);

        RawConfig config;
        config.setValueByPath("SwitchInputMethodBehavior",
                              "Commit default selection");
        pinyin->setConfig(config);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        auto sentence =
            ic->inputPanel().candidateList()->candidate(0).text().toString();
        testfrontend->call<ITestFrontend::pushCommitExpectation>(sentence);
        sendControlSpace(testfrontend, ic);

        config.setValueByPath("SwitchInputMethodBehavior", "Clear");
        pinyin->setConfig(config);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        sendControlSpace(testfrontend, ic);
    });
}

void testSelectByChar(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("g"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("g"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("z"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("u"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("b"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("g"), false);

        testfrontend->call<ITestFrontend::pushCommitExpectation>("你好主病");
        findAndSelectCandidate(ic, "你好");
        auto candidateIdx = findCandidateOrDie(ic, "公主");
        ic->inputPanel().candidateList()->toBulkCursor()->setGlobalCursorIndex(
            candidateIdx);
        // With default config, this should select "主".
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("]"), false);
        findAndSelectCandidate(ic, "病");
    });
}

void testUppercase(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::pushCommitExpectation>("Apple");

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("A"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("l"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("e"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("space"), false);

        testfrontend->call<ITestFrontend::pushCommitExpectation>("iPhone");

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("P"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("e"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("space"), false);
    });
}

void testForget(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        auto *candidateList = ic->inputPanel().candidateList().get();
        const auto &cand = candidateList->candidate(0);
        auto *actionable = candidateList->toActionable();
        FCITX_ASSERT(actionable);
        FCITX_ASSERT(actionable->hasAction(cand));
        auto actions = actionable->candidateActions(cand);
        FCITX_ASSERT(!actions.empty());
        FCITX_ASSERT(actions[0].id() == 0);
        actionable->triggerAction(cand, 0);
        FCITX_ASSERT(ic->inputPanel().candidateList());
    });
}

void testActionInStrokeFilter(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        // Target ppp for 彡
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        auto *candidateList = ic->inputPanel().candidateList().get();
        findCandidateOrDie(ic, "彡");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("`"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        candidateList = ic->inputPanel().candidateList().get();
        FCITX_ASSERT(findCandidate(ic, "彡") < 0);
        int index = findCandidateOrDie(ic, "䫠");
        const auto &cand = candidateList->candidate(index);
        auto *actionable = candidateList->toActionable();
        FCITX_ASSERT(actionable);
        FCITX_ASSERT(actionable->hasAction(cand));
        auto actions = actionable->candidateActions(cand);
        FCITX_ASSERT(!actions.empty());
        FCITX_ASSERT(actions[0].id() == 0);
        actionable->triggerAction(cand, 0);
        FCITX_ASSERT(ic->inputPanel().candidateList());
    });
}

void testPinyinTabFilter(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin");
        FCITX_ASSERT(pinyin);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("x"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        findCandidateOrDie(ic, "西安");

        auto getActions = [ic]() {
            auto *tabbed = ic->inputPanel().candidateList()->toTabbed();
            FCITX_ASSERT(tabbed);
            auto actionSpan = tabbed->tabActions();
            return std::vector<CandidateAction>{actionSpan.begin(),
                                                actionSpan.end()};
        };
        auto findAction = [&getActions](std::string_view name) {
            auto actions = getActions();
            auto it = std::ranges::find_if(actions, [name](const auto &action) {
                return action.text() == name;
            });
            FCITX_ASSERT(it != actions.end()) << "Missing tab action: " << name;
            return *it;
        };
        auto triggerByName = [ic, &findAction](std::string_view name) {
            auto action = findAction(name);
            ic->inputPanel().candidateList()->toTabbed()->triggerTabAction(
                action.id());
        };
        auto checkedActionsAre = [&getActions](std::initializer_list<int> ids) {
            std::unordered_set<int> checkedIds;
            for (const auto &action : getActions()) {
                if (action.isChecked()) {
                    checkedIds.insert(action.id());
                }
            }
            return checkedIds == std::unordered_set<int>{ids};
        };

        auto actions = getActions();
        FCITX_ASSERT(actions[0].text() == "xian");
        FCITX_ASSERT(!actions[0].isCheckable());
        FCITX_ASSERT(!actions[0].isChecked());
        const auto xiAction = findAction("xi");
        FCITX_ASSERT(!xiAction.isCheckable());
        const auto singleAction = findAction("单字");
        FCITX_ASSERT(singleAction.isCheckable());
        FCITX_ASSERT(!singleAction.isChecked());

        // Pin "xian": removes "西安" and leaves no remaining pinyin actions.
        triggerByName("xian");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        FCITX_ASSERT(findCandidate(ic, "先") >= 0);
        actions = getActions();
        FCITX_ASSERT(actions.size() == 3);
        FCITX_ASSERT(actions[0].text() == "单字");
        FCITX_ASSERT(actions[1].isSeparator());
        FCITX_ASSERT(actions[2].text() == "笔画");
        FCITX_ASSERT(checkedActionsAre({}));

        // BackSpace unpins "xian".
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findCandidate(ic, "西安") >= 0);
        FCITX_ASSERT(findAction("xian").text() == "xian");
        FCITX_ASSERT(findAction("xi").text() == "xi");

        // Pin "xi": preedit updates and next tab actions advance to "an".
        triggerByName("xi");
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "xi an");
        FCITX_ASSERT(findCandidate(ic, "西安") >= 0);
        FCITX_ASSERT(findAction("an").text() == "an");
        FCITX_ASSERT(checkedActionsAre({}));

        // Single char filter works with pinned pinyin.
        triggerByName("单字");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        FCITX_ASSERT(findCandidate(ic, "西") >= 0);
        FCITX_ASSERT(checkedActionsAre({singleAction.id()}));

        // Trigger single char action again unchecks it.
        triggerByName("单字");
        FCITX_ASSERT(findCandidate(ic, "西安") >= 0);
        FCITX_ASSERT(checkedActionsAre({}));

        // Re-check single char, then pin "an": single char stays checked.
        triggerByName("单字");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        triggerByName("an");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        FCITX_ASSERT(findCandidate(ic, "西") >= 0);
        FCITX_ASSERT(ic->inputPanel().candidateList()->cursorIndex() == 0);
        FCITX_ASSERT(checkedActionsAre({singleAction.id()}));
        actions = getActions();
        FCITX_ASSERT(actions.size() == 3);
        FCITX_ASSERT(actions[0].text() == "单字");
        FCITX_ASSERT(actions[1].isSeparator());
        FCITX_ASSERT(actions[2].text() == "笔画");

        // Stroke action should not uncheck single char action.
        triggerByName("笔画");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        FCITX_ASSERT(checkedActionsAre({}));

        actions = getActions();
        FCITX_ASSERT(actions.size() >= 2);
        FCITX_ASSERT(actions[actions.size() - 2].isSeparator());
        FCITX_ASSERT(actions.back().text() == "返回");
        ic->inputPanel().candidateList()->toTabbed()->triggerTabAction(
            actions.back().id());
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        FCITX_ASSERT(checkedActionsAre({singleAction.id()}));

        // BackSpace with empty stroke buffer exits stroke mode without
        // unchecking single char or unpinning pinyin.
        triggerByName("笔画");
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        FCITX_ASSERT(checkedActionsAre({singleAction.id()}));

        // BackSpace unpins "an" while keeping single char checked.
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findAction("an").text() == "an");
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "xi an");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        FCITX_ASSERT(checkedActionsAre({singleAction.id()}));

        // Trigger single char action again unchecks it.
        triggerByName("单字");
        FCITX_ASSERT(findCandidate(ic, "西安") >= 0);
        FCITX_ASSERT(checkedActionsAre({}));

        // BackSpace unpins "xi", then deletes 'n'.
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findAction("xian").text() == "xian");
        FCITX_ASSERT(findAction("xi").text() == "xi");
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "xian");
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "xia");

        // Single char filter resets after clearing input.
        triggerByName("单字");
        FCITX_ASSERT(checkedActionsAre({singleAction.id()}));
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("x"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        FCITX_ASSERT(findCandidate(ic, "西安") >= 0);
        FCITX_ASSERT(checkedActionsAre({}));
    });
}

void testPinyinTabContinuousPin(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin");
        FCITX_ASSERT(pinyin);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        auto typeString = [testfrontend, &uuid](std::string_view str) {
            for (char c : str) {
                testfrontend->call<ITestFrontend::keyEvent>(
                    uuid, Key(std::string(1, c)), false);
            }
        };
        auto getActions = [ic]() {
            auto *tabbed = ic->inputPanel().candidateList()->toTabbed();
            FCITX_ASSERT(tabbed);
            auto actionSpan = tabbed->tabActions();
            return std::vector<CandidateAction>{actionSpan.begin(),
                                                actionSpan.end()};
        };
        auto triggerByName = [ic, &getActions](std::string_view name) {
            auto actions = getActions();
            auto it = std::ranges::find_if(actions, [name](const auto &action) {
                return action.text() == name;
            });
            FCITX_ASSERT(it != actions.end()) << "Missing tab action: " << name;
            ic->inputPanel().candidateList()->toTabbed()->triggerTabAction(
                it->id());
        };

        typeString("wofangan");
        findCandidateOrDie(ic, "我方案");

        // Continuously pin "wo" -> "fan" -> "gan".
        triggerByName("wo");
        triggerByName("fan");
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "wo fan gan");
        FCITX_ASSERT(findCandidate(ic, "我反感") >= 0);
        FCITX_ASSERT(findCandidate(ic, "我方案") < 0);
        triggerByName("gan");
        auto actions = getActions();
        FCITX_ASSERT(actions.size() == 3);
        FCITX_ASSERT(actions[0].text() == "单字");

        // Selecting "我" keeps subsequent pins active.
        findAndSelectCandidate(ic, "我");
        FCITX_ASSERT(findCandidate(ic, "反感") >= 0);
        FCITX_ASSERT(findCandidate(ic, "方案") < 0);

        // LIFO BackSpace: unselect "我" -> unpin "gan" -> unpin "fan".
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findCandidate(ic, "我反感") >= 0);
        FCITX_ASSERT(findCandidate(ic, "我方案") < 0);
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findCandidate(ic, "我方案") >= 0);

        // When BackSpaceToUnselect is disabled, BackSpace erases directly.
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        RawConfig config;
        config.setValueByPath("BackSpaceToUnselect", "False");
        pinyin->setConfig(config);
        typeString("xian");
        triggerByName("xi");
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "xi an");
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "xi a");
        config.setValueByPath("BackSpaceToUnselect", "True");
        pinyin->setConfig(config);

        // Active pin in the unselected part suppresses custom phrase lookup,
        // while unpinned unselected input (including after partial selection)
        // still matches custom phrases.
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        typeString("xian");
        {
            const auto xianIdx = findCandidateOrDie(ic, "西安");
            auto *candidateList = ic->inputPanel().candidateList().get();
            const auto &cand =
                candidateList->toBulk()->candidateFromAll(xianIdx);
            auto *actionable = candidateList->toActionable();
            FCITX_ASSERT(actionable);
            // Pin "西安" to top as custom phrase for "xian".
            actionable->triggerAction(cand, 1);
        }
        FCITX_ASSERT(findCandidateOrDie(ic, "西安") == 0);

        triggerByName("xian");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);

        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findCandidateOrDie(ic, "西安") == 0);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        typeString("nixian");
        findAndSelectCandidate(ic, "你");
        FCITX_ASSERT(findCandidateOrDie(ic, "西安") == 0);
        triggerByName("xian");
        FCITX_ASSERT(findCandidate(ic, "西安") < 0);
        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        FCITX_ASSERT(findCandidateOrDie(ic, "西安") == 0);
        {
            auto *candidateList = ic->inputPanel().candidateList().get();
            const auto &cand = candidateList->toBulk()->candidateFromAll(0);
            candidateList->toActionable()->triggerAction(cand, 2);
        }
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
    });
}

void testPinyinTabFilterWithSeparator(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin");
        FCITX_ASSERT(pinyin);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("x"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("'"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("'"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        findAndSelectCandidate(ic, "西");
        auto *tabbed = ic->inputPanel().candidateList()->toTabbed();
        FCITX_ASSERT(tabbed);
        auto actionSpan = tabbed->tabActions();
        FCITX_ASSERT(std::ranges::none_of(actionSpan, [](const auto &a) {
            return a.text().starts_with('\'');
        }));
        auto anIt = std::ranges::find_if(
            actionSpan, [](const auto &a) { return a.text() == "an"; });
        FCITX_ASSERT(anIt != actionSpan.end());
        tabbed->triggerTabAction(anIt->id());
        FCITX_ASSERT(findCandidate(ic, "安") >= 0);
        auto actionsAfter =
            ic->inputPanel().candidateList()->toTabbed()->tabActions();
        FCITX_ASSERT(actionsAfter.size() == 3);
        FCITX_ASSERT(actionsAfter[0].text() == "单字");
    });
}

void testPinyinPinnedPreeditHighlight(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin");
        FCITX_ASSERT(pinyin);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        auto typeString = [testfrontend, &uuid](std::string_view str) {
            for (char c : str) {
                testfrontend->call<ITestFrontend::keyEvent>(
                    uuid, Key(std::string(1, c)), false);
            }
        };
        auto triggerByName = [ic](std::string_view name) {
            auto *tabbed = ic->inputPanel().candidateList()->toTabbed();
            FCITX_ASSERT(tabbed);
            auto actionSpan = tabbed->tabActions();
            auto it = std::ranges::find_if(
                actionSpan, [name](const auto &a) { return a.text() == name; });
            FCITX_ASSERT(it != actionSpan.end())
                << "Missing tab action: " << name;
            tabbed->triggerTabAction(it->id());
        };
        auto assertText = [](const Text &text,
                             std::initializer_list<
                                 std::pair<std::string_view, TextFormatFlags>>
                                 expected,
                             int expectedCursor) {
            FCITX_ASSERT(text.size() == expected.size())
                << "Text size mismatch: " << text;
            FCITX_ASSERT(text.cursor() == expectedCursor)
                << "Cursor mismatch: " << text.cursor()
                << " != " << expectedCursor << " for " << text;
            int i = 0;
            for (const auto &[str, flags] : expected) {
                FCITX_ASSERT(text.stringAt(i) == str)
                    << "Piece " << i << ": " << text.stringAt(i)
                    << " != " << str;
                FCITX_ASSERT(text.formatAt(i) == flags)
                    << "Format " << i << ": "
                    << static_cast<int>(text.formatAt(i))
                    << " != " << static_cast<int>(flags);
                ++i;
            }
        };

        // 1. Panel preedit (PreeditMode::No): unpinned, multi-pin, partial
        // selection + pin, and unpin.
        typeString("wofangan");
        assertText(ic->inputPanel().preedit(),
                   {{"wo fang an", TextFormatFlag::NoFlag}}, 10);

        triggerByName("wo");
        assertText(ic->inputPanel().preedit(),
                   {{"wo", TextFormatFlag::HighLight},
                    {" fang an", TextFormatFlag::NoFlag}},
                   10);

        triggerByName("fan");
        assertText(ic->inputPanel().preedit(),
                   {{"wo fan", TextFormatFlag::HighLight},
                    {" gan", TextFormatFlag::NoFlag}},
                   10);

        triggerByName("gan");
        assertText(ic->inputPanel().preedit(),
                   {{"wo fan gan", TextFormatFlag::HighLight}}, 10);

        // Selecting "我" keeps only remaining pinned part highlighted.
        findAndSelectCandidate(ic, "我");
        assertText(ic->inputPanel().preedit(),
                   {{"我", TextFormatFlag::NoFlag},
                    {"fan gan", TextFormatFlag::HighLight}},
                   10);

        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        assertText(ic->inputPanel().preedit(),
                   {{"wo fan gan", TextFormatFlag::HighLight}}, 10);

        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        assertText(ic->inputPanel().preedit(),
                   {{"wo fan", TextFormatFlag::HighLight},
                    {" gan", TextFormatFlag::NoFlag}},
                   10);

        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        assertText(ic->inputPanel().preedit(),
                   {{"wo", TextFormatFlag::HighLight},
                    {" fang an", TextFormatFlag::NoFlag}},
                   10);

        testfrontend->call<ITestFrontend::keyEvent>(
            uuid, Key(FcitxKey_BackSpace), false);
        assertText(ic->inputPanel().preedit(),
                   {{"wo fang an", TextFormatFlag::NoFlag}}, 10);

        // 2. Leading separator before pin and separator between pins.
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        typeString("xi''an");
        findAndSelectCandidate(ic, "西");
        triggerByName("an");
        assertText(ic->inputPanel().preedit(),
                   {{"西'' ", TextFormatFlag::NoFlag},
                    {"an", TextFormatFlag::HighLight}},
                   8);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        typeString("xi'an");
        triggerByName("xi");
        assertText(ic->inputPanel().preedit(),
                   {{"xi", TextFormatFlag::HighLight},
                    {" ' an", TextFormatFlag::NoFlag}},
                   7);
        triggerByName("an");
        assertText(ic->inputPanel().preedit(),
                   {{"xi ' an", TextFormatFlag::HighLight}}, 7);

        // 3. Client preedit in ComposingPinyin mode (cursor at actual position
        // vs fixed at beginning).
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        ic->setCapabilityFlags(CapabilityFlag::Preedit);
        RawConfig config;
        config.setValueByPath("PreeditMode", "Composing pinyin");
        config.setValueByPath("PreeditCursorPositionAtBeginning", "False");
        pinyin->setConfig(config);

        typeString("xian");
        triggerByName("xi");
        assertText(
            ic->inputPanel().clientPreedit(),
            {{"xi", {TextFormatFlag::HighLight, TextFormatFlag::Underline}},
             {" an", TextFormatFlag::Underline}},
            5);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        config.setValueByPath("PreeditCursorPositionAtBeginning", "True");
        pinyin->setConfig(config);

        typeString("xian");
        triggerByName("xi");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key(FcitxKey_Left),
                                                    false);
        assertText(
            ic->inputPanel().clientPreedit(),
            {{"xi",
              {TextFormatFlag::HighLight, TextFormatFlag::Underline,
               TextFormatFlag::Bold}},
             {" a", {TextFormatFlag::HighLight, TextFormatFlag::Underline}},
             {"n", TextFormatFlag::Underline}},
            0);

        // 4. PinyinPreeditMode::Pinyin with multibyte "ü" and Shuangpin.
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        ic->setCapabilityFlags(CapabilityFlags{});
        config.setValueByPath("PinyinInPreedit", "True");
        pinyin->setConfig(config);

        typeString("lve");
        triggerByName("lü");
        assertText(
            ic->inputPanel().preedit(),
            {{"lü", TextFormatFlag::HighLight}, {" e", TextFormatFlag::NoFlag}},
            5);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        instance->setCurrentInputMethod(ic, "shuangpin", true);
        typeString("nihk");
        triggerByName("ni");
        assertText(ic->inputPanel().preedit(),
                   {{"ni", TextFormatFlag::HighLight},
                    {" hao", TextFormatFlag::NoFlag}},
                   6);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Escape"), false);
        config.setValueByPath("PinyinInPreedit", "False");
        pinyin->setConfig(config);
    });
}

void testPinyinCorrectionLayout(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin");
        FCITX_ASSERT(pinyin);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        auto typeString = [testfrontend, &uuid, ic](std::string_view str) {
            ic->reset();
            for (char c : str) {
                testfrontend->call<ITestFrontend::keyEvent>(
                    uuid, Key(std::string(1, c)), false);
            }
        };

        // 'l' is vertically below 'o' on QWERTY (not same-row adjacent),
        // so "zhlngguo" -> "中国" requires QWERTY (2D).
        RawConfig config;
        config.setValueByPath("Fuzzy/Correction", "QWERTY");
        pinyin->setConfig(config);
        typeString("zhlngguo");
        FCITX_ASSERT(findCandidate(ic, "中国") < 0);

        config.setValueByPath("Fuzzy/Correction", "QWERTY (2D)");
        pinyin->setConfig(config);
        typeString("zhlngguo");
        findCandidateOrDie(ic, "中国");

        config.setValueByPath("Fuzzy/Correction", "None");
        pinyin->setConfig(config);
        ic->reset();
    });
}

void testPin(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("t"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("o"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("g"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("y"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("i"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("n"), false);
        auto index1 = findCandidateOrDie(ic, "同音");
        auto index2 = findCandidateOrDie(ic, "痛饮");
        const auto oldIndex1 = index1;
        const auto oldIndex2 = index2;
        FCITX_INFO() << "同音:" << index1 << " "
                     << "痛饮:" << index2;
        {
            auto *candidateList = ic->inputPanel().candidateList().get();
            // Pin the one that is after.
            const auto &cand =
                candidateList->candidate(std::max(index1, index2));
            auto *actionable = candidateList->toActionable();
            FCITX_ASSERT(actionable);
            FCITX_ASSERT(actionable->hasAction(cand));
            auto actions = actionable->candidateActions(cand);
            FCITX_ASSERT(!actions.empty());
            FCITX_ASSERT(std::ranges::any_of(
                actions, [](const auto &a) { return a.id() == 1; }));
            FCITX_ASSERT(!std::ranges::any_of(
                actions, [](const auto &a) { return a.id() == 2; }));
            // This is pin action, 痛饮 should be pined to head.
            actionable->triggerAction(cand, 1);
        }
        index1 = findCandidateOrDie(ic, "同音");
        index2 = findCandidateOrDie(ic, "痛饮");
        FCITX_INFO() << "同音:" << index1 << " "
                     << "痛饮:" << index2;
        FCITX_ASSERT(index1 != oldIndex1);
        FCITX_ASSERT(index2 != oldIndex2);
        FCITX_ASSERT(std::min(index1, index2) == 0);

        {
            auto *candidateList = ic->inputPanel().candidateList().get();
            const auto &candNew = candidateList->candidate(index2);
            auto *actionable = candidateList->toActionable();
            FCITX_ASSERT(actionable);
            FCITX_ASSERT(actionable->hasAction(candNew));
            auto actions = actionable->candidateActions(candNew);
            FCITX_ASSERT(!actions.empty());
            // Check if deletable action is there.
            FCITX_ASSERT(std::ranges::any_of(
                actions, [](const auto &a) { return a.id() == 2; }));
            // This is delete custom phrase action, 痛饮 should be pined to
            // head.
            actionable->triggerAction(candNew, 2);
        }
        index1 = findCandidateOrDie(ic, "同音");
        index2 = findCandidateOrDie(ic, "痛饮");
        FCITX_INFO() << "同音:" << index1 << " "
                     << "痛饮:" << index2;
        FCITX_ASSERT(index1 == oldIndex1);
        FCITX_ASSERT(index2 == oldIndex2);
    });
}

void testQuickPhraseTrigger(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("w"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("w"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("w"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("."), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "www.");

        ic->reset();
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("b"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("b"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("."), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "bbs.");

        ic->reset();
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("u"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("e"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("r"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("@"), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "user@");

        ic->reset();
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("t"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("t"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("p"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key(":"), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "http:");

        ic->reset();
        // htt: shouldn't trigger.
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("h"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("t"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("t"), false);

        FCITX_ASSERT(ic->inputPanel().candidateList());
        FCITX_ASSERT(!ic->inputPanel().candidateList()->empty());
        const auto firstCandidate =
            ic->inputPanel().candidateList()->candidate(0).text().toString();
        testfrontend->call<ITestFrontend::pushCommitExpectation>(
            firstCandidate);
        testfrontend->call<ITestFrontend::pushCommitExpectation>("：");

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key(":"), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "");
    });
}

void testVQuickPhraseTrigger(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");

        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("v"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("."), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "v.");

        instance->setCurrentInputMethod(ic, "shuangpin", true);
        ic->reset();
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("V"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("."), false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "V.");
    });
}

void testShuangpinSpell(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *pinyin = instance->addonManager().addon("pinyin");
        FCITX_ASSERT(pinyin);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "shuangpin", true);

        auto typeString = [&](std::string_view s) {
            ic->reset();
            for (char c : s) {
                if (c == ';') {
                    testfrontend->call<ITestFrontend::keyEvent>(
                        uuid, Key(FcitxKey_semicolon), false);
                } else if (c == '\'') {
                    testfrontend->call<ITestFrontend::keyEvent>(
                        uuid, Key(FcitxKey_apostrophe), false);
                } else {
                    testfrontend->call<ITestFrontend::keyEvent>(
                        uuid, Key(std::string(1, c)), false);
                }
            }
        };

        auto findAsciiCandidate = [&]() -> std::string {
            auto candList = ic->inputPanel().candidateList();
            if (!candList) {
                return "";
            }
            for (int i = 0; i < candList->toBulk()->totalSize(); i++) {
                const auto text =
                    candList->toBulk()->candidateFromAll(i).text().toString();
                if (text.size() >= 2 &&
                    std::ranges::all_of(
                        text, [](unsigned char ch) { return ch < 0x80; })) {
                    return text;
                }
            }
            return "";
        };

        // 1. Valid 2-pair even-length and long English words in Ziranma.
        for (const auto &[input, expected] : std::initializer_list<
                 std::pair<std::string_view, std::string_view>>{
                 {"code", "code"},
                 {"time", "time"},
                 {"mode", "mode"},
                 {"diff", "diff"},
                 {"repo", "repo"},
                 {"dark", "dark"},
                 {"gold", "gold"},
                 {"dont", "don't"},
                 {"cant", "can't"},
                 {"docker", "docker"},
                 {"config", "configuration"},
                 {"developer", "developer"},
                 {"wordl", "world"},
                 {"systme", "system"},
                 {"pyhton", "python"},
                 {"githb", "GitHub"},
                 {"the", "the"},
                 {"in", "in"},
                 {"im", "I'm"}}) {
            typeString(input);
            const int idx = findCandidateOrDie(ic, expected);
            FCITX_ASSERT(idx >= 1) << "Expected " << expected
                                   << " not to steal candidate 0 for " << input;
        }
        // Invalid 2-letter SP "in"/"im" should only keep exact match, not
        // prefixes like "into"/"important".
        typeString("in");
        FCITX_ASSERT(findCandidate(ic, "into") < 0);
        typeString("im");
        FCITX_ASSERT(findCandidate(ic, "important") < 0);

        // 2. Normal Chinese Shuangpin words and odd-length prefixes should not
        // pollute candidates with English words.
        for (const std::string_view zhInput :
             {"n", "ni", "go", "ai", "nih", "nihk", "v", "vsg", "vsgo", "w",
              "wom", "womf", "jnt", "uur", "uuruf", "xit", "renk", "loma",
              "ni'hk"}) {
            typeString(zhInput);
            const auto asciiCand = findAsciiCandidate();
            FCITX_ASSERT(asciiCand.empty())
                << "Unexpected English candidate \"" << asciiCand
                << "\" for Chinese Shuangpin input: " << zhInput;
        }

        // 3. Partial selection should only evaluate unselected text.
        typeString("nihkwomf");
        findAndSelectCandidate(ic, "你好");
        FCITX_ASSERT(findAsciiCandidate().empty());

        typeString("nihkcode");
        findAndSelectCandidate(ic, "你好");
        FCITX_ASSERT(findCandidateOrDie(ic, "code") >= 1);

        // 4. Uppercase English stays at candidate 0.
        testfrontend->call<ITestFrontend::pushCommitExpectation>("Apple");
        typeString("Apple");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("space"), false);

        // 5. MS Shuangpin ';' (-ing) must not trigger English hints.
        RawConfig config;
        config.setValueByPath("ShuangpinProfile", "MS");
        pinyin->setConfig(config);
        typeString("m;tm");
        FCITX_ASSERT(findAsciiCandidate().empty());

        // 6. Xiaohe raw fallback ("public" -> "pu bl ic") must still suggest
        // "public" (including when cursor splits a pair like "publi|c"), while
        // cursor splitting a trailing raw fallback ("nib|l") must not leak the
        // post-cursor raw fallback into prefix planning.
        config.setValueByPath("ShuangpinProfile", "Xiaohe");
        pinyin->setConfig(config);
        typeString("public");
        FCITX_ASSERT(findCandidateOrDie(ic, "public") >= 1);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Left"), false);
        FCITX_ASSERT(findCandidateOrDie(ic, "public") >= 1);

        typeString("nibl");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Left"), false);
        FCITX_ASSERT(findAsciiCandidate().empty());

        // Cursor splitting a valid Shuangpin pair should still hint English
        // like full Pinyin, without polluting normal Chinese phrases.
        config.setValueByPath("ShuangpinProfile", "Ziranma");
        pinyin->setConfig(config);
        typeString("python");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Left"), false);
        FCITX_ASSERT(findCandidateOrDie(ic, "python") >= 1);

        typeString("nihc");
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Left"), false);
        FCITX_ASSERT(findAsciiCandidate().empty());

        // 7. Invalid Shuangpin should still suggest English when PartialSp is
        // enabled, without polluting Chinese Jianpin.
        config.setValueByPath("Fuzzy/PartialSp", "True");
        pinyin->setConfig(config);
        for (const auto &[input, expected] : std::initializer_list<
                 std::pair<std::string_view, std::string_view>>{
                 {"in", "in"},
                 {"git", "git"},
                 {"file", "file"},
                 {"test", "test"},
                 {"window", "window"}}) {
            typeString(input);
            FCITX_ASSERT(findCandidateOrDie(ic, expected) >= 1);
        }
        for (const std::string_view jpInput : {"vsgr", "vsgrm", "wm"}) {
            typeString(jpInput);
            FCITX_ASSERT(findAsciiCandidate().empty())
                << "Unexpected English candidate for PartialSp input: "
                << jpInput;
        }

        // Restore default Ziranma profile and PartialSp setting.
        config.setValueByPath("Fuzzy/PartialSp", "False");
        pinyin->setConfig(config);
        ic->reset();
    });
}

void testPinyinSpell(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        auto typeString = [&](std::string_view s) {
            ic->reset();
            for (char c : s) {
                if (c == '\'') {
                    testfrontend->call<ITestFrontend::keyEvent>(
                        uuid, Key(FcitxKey_apostrophe), false);
                } else {
                    testfrontend->call<ITestFrontend::keyEvent>(
                        uuid, Key(std::string(1, c)), false);
                }
            }
        };

        auto findAsciiCandidate = [&]() -> std::string {
            auto candList = ic->inputPanel().candidateList();
            if (!candList) {
                return "";
            }
            for (int i = 0; i < candList->toBulk()->totalSize(); i++) {
                const auto text =
                    candList->toBulk()->candidateFromAll(i).text().toString();
                if (text.size() >= 2 &&
                    std::ranges::all_of(
                        text, [](unsigned char ch) { return ch < 0x80; })) {
                    return text;
                }
            }
            return "";
        };

        // 1. Common English words (valid Pinyin, mixed consonant clusters,
        // i/u/v starts, and consonant-only tech acronyms) should be suggested
        // without stealing candidate 0.
        for (const auto &[input, expected] : std::initializer_list<
                 std::pair<std::string_view, std::string_view>>{
                 {"code", "code"},     {"mode", "mode"},
                 {"diff", "diff"},     {"repo", "repo"},
                 {"header", "header"}, {"manage", "manage"},
                 {"docker", "docker"}, {"config", "configuration"},
                 {"github", "GitHub"}, {"china", "china"},
                 {"human", "human"},   {"sense", "sense"},
                 {"range", "range"},   {"the", "the"},
                 {"in", "in"},         {"im", "I'm"},
                 {"wordl", "world"},   {"shoudl", "should"},
                 {"systme", "system"}, {"pyhton", "python"},
                 {"githb", "GitHub"},  {"ssh", "SSH"},
                 {"xml", "XML"},       {"html", "HTML"},
                 {"http", "HTTP"}}) {
            typeString(input);
            const int idx = findCandidateOrDie(ic, expected);
            FCITX_ASSERT(idx >= 1) << "Expected " << expected
                                   << " not to steal candidate 0 for " << input;
        }
        // Invalid 2-letter Pinyin "in"/"im" should only keep exact match, not
        // prefixes like "into"/"important".
        typeString("in");
        FCITX_ASSERT(findCandidate(ic, "into") < 0);
        typeString("im");
        FCITX_ASSERT(findCandidate(ic, "important") < 0);

        // 2. Normal full Pinyin words (including short-syllable words that
        // legacy weights falsely triggered on), single valid syllables,
        // Jianpin abbreviations, and separator inputs should not pollute
        // candidates with English words.
        for (const std::string_view zhInput :
             {"a",       "ni",     "nihao", "zhongguo", "wode",  "yige",
              "shurufa", "woaini", "tade",  "bude",     "cant",  "lvyou",
              "nvren",   "nvxing", "hao",   "shang",    "sheng", "cha",
              "wen",     "zg",     "bzd",   "wsm",      "zgr",   "srf",
              "wm",      "xi'an"}) {
            typeString(zhInput);
            const auto asciiCand = findAsciiCandidate();
            FCITX_ASSERT(asciiCand.empty())
                << "Unexpected English candidate \"" << asciiCand
                << "\" for Chinese Pinyin input: " << zhInput;
        }

        // 3. Partial selection should only evaluate unselected text.
        typeString("nihaowode");
        findAndSelectCandidate(ic, "你好");
        FCITX_ASSERT(findAsciiCandidate().empty());

        typeString("nihaocode");
        findAndSelectCandidate(ic, "你好");
        FCITX_ASSERT(findCandidateOrDie(ic, "code") >= 1);

        ic->reset();
    });
}

void testPunctuationWithCursorAtBeginning(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        ic->setCapabilityFlags(CapabilityFlag::SurroundingText);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        ic->reset();
        ic->surroundingText().setText("text", 0, 0);
        FCITX_ASSERT(ic->surroundingText().isValid());
        // Cursor zero has no preceding character.
        ic->updateSurroundingText();
        testfrontend->call<ITestFrontend::pushCommitExpectation>("。");
        FCITX_ASSERT(testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("."), false));
    });
}

void testPunctuation(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        testfrontend->call<ITestFrontend::pushCommitExpectation>("。");
        FCITX_ASSERT(testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("."), false));
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("1"), false));
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("."), false));
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("1"), false));
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("."), false));
        // This is cancel last eng.
        testfrontend->call<ITestFrontend::pushCommitExpectation>("。");
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("BackSpace"), false));

        auto event = instance->eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, now(CLOCK_MONOTONIC) + 2000000, 0,
            [instance](EventSourceTime *event, uint64_t) {
                testPunctuationPart2(instance);
                delete event;
                return true;
            });
        (void)event.release();
    });
}

void testPunctuationPart2(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);
        instance->setCurrentInputMethod(ic, "pinyin", true);

        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("1"), false));
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("."), false));
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("space"), false));
        // This should not cancel last eng.
        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("BackSpace"), false));

        endTestEvent = instance->eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, now(CLOCK_MONOTONIC) + 2000000, 0,
            [instance](EventSourceTime *, uint64_t) {
                instance->exit();
                return true;
            });
    });
}

} // namespace

int main() {
    setupTestingEnvironment(
        TESTING_BINARY_DIR, {"bin"},
        {TESTING_BINARY_DIR "/test", TESTING_BINARY_DIR "/im",
         TESTING_BINARY_DIR "/modules", TESTING_SOURCE_DIR "/modules",
         StandardPaths::fcitxPath("pkgdatadir")});
    // fcitx::Log::setLogRule("default=5,table=5,libime-table=5");
    char arg0[] = "testpinyin";
    char arg1[] = "--disable=all";
    char arg2[] = "--enable=testim,testfrontend,pinyin,punctuation,"
                  "pinyinhelper,spell,quickphrase";
    char *argv[] = {arg0, arg1, arg2};
    fcitx::Log::setLogRule("default=5,pinyin=5,*=5");
    Instance instance(FCITX_ARRAY_SIZE(argv), argv);
    instance.addonManager().registerDefaultLoader(nullptr);
    setup(&instance);
    testBasic(&instance);
    testSelectByChar(&instance);
    testUppercase(&instance);
    testForget(&instance);
    testActionInStrokeFilter(&instance);
    testPinyinTabFilter(&instance);
    testPinyinTabContinuousPin(&instance);
    testPinyinTabFilterWithSeparator(&instance);
    testPinyinPinnedPreeditHighlight(&instance);
    testPinyinCorrectionLayout(&instance);
    testPin(&instance);
    testQuickPhraseTrigger(&instance);
    testVQuickPhraseTrigger(&instance);
    testPinyinSpell(&instance);
    testShuangpinSpell(&instance);
    testPunctuationWithCursorAtBeginning(&instance);
    testPunctuation(&instance);
    instance.exec();
    endTestEvent.reset();
    return 0;
}
