// Not native: the speech extension's side of Creature (docs/extensions.md,
// rows 1 to 4).  Kept out of creature.cpp so the recovered code there only
// gains the branches that call these.

#include "../creature.hpp"

#include "../../common/extensions.hpp"
#include "planner.hpp"
#include "snapshot.hpp"
#include "speech_trace.hpp"
#include "urge.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <string>

namespace creatures1::creatures {

namespace {

speech::UrgeSettings urge_settings() {
    speech::UrgeSettings settings;
    switch (common::extension_setting("SpeechTalkativeness")) {
    case 0:
        settings.talkativeness = speech::Talkativeness::quiet;
        break;
    case 2:
        settings.talkativeness = speech::Talkativeness::chatty;
        break;
    default:
        settings.talkativeness = speech::Talkativeness::normal;
        break;
    }
    return settings;
}

int attended_category(const Creature& creature,
                      Creature::CreatureSpeechPhraseHost& host) {
    const objects::Object* target = creature.motion_link();
    return target == nullptr ? -1 : host.attention_record_index(*target);
}

int own_category(Creature& creature, Creature::CreatureSpeechPhraseHost& host) {
    return host.attention_record_index(host.object_for_creature(creature));
}

void remember(speech::PlannerMemory& memory,
              const speech::SpeechSnapshot& snapshot) {
    memory.valid = true;
    memory.drives = snapshot.drives;
    memory.reward = snapshot.reward;
    memory.punishment = snapshot.punishment;
}

// Says `utterance`: the text, its teaching events (before and after the
// voice, as native's action phrase queues them) and a trace line.
bool say(Creature& creature, speech::Utterance& utterance,
         const speech::SpeechSnapshot& snapshot, speech::Occasion occasion,
         bool teach_all, int own, Creature::CreatureSpeechPhraseHost& host) {
    std::array<const char*, speech::kWordCount> words{};
    for (std::size_t i = 0; i < words.size(); ++i) {
        words[i] = creature.learned_word_record(i).response_word;
    }
    const std::string text = speech::render_utterance(utterance, words);
    if (text.empty()) {
        return false;
    }
    const std::vector<speech::TeachEvent> teaching =
        speech::plan_teaching(utterance, snapshot, own, teach_all);

    objects::Object& self = host.object_for_creature(creature);
    for (const speech::TeachEvent& event : teaching) {
        if (event.before_voice) {
            host.queue_speech_event(self, event.slot, 0);
        }
    }
    std::int32_t delay = 0;
    host.speak_text_with_voice(creature, text, delay);
    std::string taught;
    for (const speech::TeachEvent& event : teaching) {
        if (!event.before_voice) {
            host.queue_speech_event(self, event.slot, delay);
        }
        char item[8];
        std::snprintf(item, sizeof item, "%s%02x", taught.empty() ? "" : ",",
                      static_cast<unsigned>(event.slot));
        taught += item;
    }

    char detail[96];
    std::snprintf(detail, sizeof detail,
                  "frame=%s drive=%d object=%d experience=%d score=%d "
                  "taught=%s",
                  speech::frame_name(utterance.frame), utterance.drive,
                  utterance.object_category, utterance.from_experience ? 1 : 0,
                  utterance.score, taught.empty() ? "-" : taught.c_str());
    speech::trace_speech(creature, occasion, text, snapshot.attended_category,
                         detail);

    speech::SpeechState& state = creature.speech_state();
    ++state.phrases_said;
    if (utterance.frame == speech::Frame::intent) {
        state.memory.last_spoken_action = snapshot.action;
    }
    return true;
}

}  // namespace

bool Creature::speak_planned(speech::NativeForm form,
                             CreatureSpeechPhraseHost& phrase_host) {
    const int own = own_category(*this, phrase_host);
    const speech::SpeechSnapshot snapshot = speech::take_speech_snapshot(
        *this, attended_category(*this, phrase_host));
    speech::PlanRequest request;
    request.occasion = speech_state_.occasion;
    request.form = form;
    request.own_category = own;
    speech::Utterance utterance =
        speech::plan_utterance(snapshot, speech_state_.memory, request);
    // Native's action phrase teaches every word it says; its drive phrase
    // teaches none, so there the plan teaches only words known for sure.
    return say(*this, utterance, snapshot, speech_state_.occasion,
               form == speech::NativeForm::action, own, phrase_host);
}

void Creature::update_speech_urge(CreatureSpeechPhraseHost& phrase_host) {
    speech::SpeechState& state = speech_state_;
    const speech::UrgeSettings settings = urge_settings();
    if (state.phrases_said != state.phrases_seen_by_urge) {
        // It spoke on a native occasion since the last update.
        speech::note_native_speech(state.urge, settings);
    }

    const speech::SpeechSnapshot snapshot = speech::take_speech_snapshot(
        *this, attended_category(*this, phrase_host));
    speech::UrgeEvents events;
    events.heard_own_name = state.heard_own_name;
    state.heard_own_name = false;
    events.listeners = phrase_host.creatures_in_speech_range(*this);

    if (speech::step_urge(state.urge, snapshot, state.memory, events,
                          settings)) {
        speech::PlanRequest request;
        request.occasion = speech::Occasion::urge;
        request.own_category = own_category(*this, phrase_host);
        speech::Utterance utterance =
            speech::plan_utterance(snapshot, state.memory, request);
        const speech::Utterance planned = utterance;
        if (speech::worth_saying(state.urge, planned) &&
            say(*this, utterance, snapshot, speech::Occasion::urge, false,
                request.own_category, phrase_host)) {
            speech::accept_utterance(state.urge, planned, settings);
        } else {
            speech::decline_utterance(state.urge);
        }
    }
    state.phrases_seen_by_urge = state.phrases_said;
    remember(state.memory, snapshot);
}

bool Creature::heard_words_address_another(const char* words,
                                           const MultibyteTextApi& text_api,
                                           CreatureHeardWordsHost& host) {
    // Split a copy as process_heard_words does, and look at each word.
    std::string copy(words);
    bool names_this_one = false;
    bool names_another = false;
    char* token = copy.data();
    while (*token != '\0') {
        while (*token == ' ') {
            ++token;
        }
        if (*token == '\0') {
            break;
        }
        char* end = token;
        while (*end != '\0' && *end != ' ') {
            end = const_cast<char*>(text_api.next_character(end));
        }
        const bool more = *end != '\0';
        *end = '\0';
        if (LC_EXT(3)) {
            speech::trim_question_mark(token);
        }
        const LearnedWordRecord& name = learned_word_records_[speech::kNameSlot];
        if ((name.recognized_word[0] != '\0' &&
             text_api.compare_strings(token, name.recognized_word) == 0) ||
            (name.response_word[0] != '\0' &&
             text_api.compare_strings(token, name.response_word) == 0)) {
            names_this_one = true;
        } else if (host.names_another_creature(*this, token, text_api)) {
            names_another = true;
        }
        if (!more) {
            break;
        }
        token = end + 1;
    }
    return names_another && !names_this_one;
}

void Creature::answer_heard_words(const speech::HeardSentence& heard,
                                  std::uint32_t phrases_before,
                                  CreatureSpeechPhraseHost& phrase_host) {
    speech::SpeechState& state = speech_state_;
    if (skeleton_.sleep_indicator_active || death_state_ != 0 ||
        state.phrases_said != phrases_before) {
        return;  // asleep, dead, or it already spoke (echo, "what")
    }
    if (!state.random_seeded) {
        state.random.seed(skeleton_.genome_source_filename);
        state.random_seeded = true;
    }
    // Confirming a command it understood: one time in four, as players
    // repeat commands.
    const bool confirm = state.random.chance(1, 4);
    const int own = own_category(*this, phrase_host);
    const speech::SpeechSnapshot snapshot = speech::take_speech_snapshot(
        *this, attended_category(*this, phrase_host));
    speech::Utterance utterance = speech::plan_answer(snapshot, heard, confirm);
    if (utterance.empty()) {
        return;
    }
    say(*this, utterance, snapshot, speech::Occasion::answer, false, own,
        phrase_host);
}

}  // namespace creatures1::creatures
