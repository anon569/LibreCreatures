// Not native: the speech extension's side of Creature (docs/extensions.md,
// rows 1 to 12).  Kept out of creature.cpp so the recovered code there only
// gains the branches that call these.

#include "../creature.hpp"

#include "../../common/extensions.hpp"
#include "conversation.hpp"
#include "memories.hpp"
#include "names.hpp"
#include "personality.hpp"
#include "planner.hpp"
#include "praise.hpp"
#include "reinforcement_signal.hpp"
#include "sleep_talk.hpp"
#include "snapshot.hpp"
#include "speech_store.hpp"
#include "speech_trace.hpp"
#include "urge.hpp"
#include "word_page.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>

namespace creatures1::creatures {

namespace {

std::uint32_t moniker(const Creature& creature);

speech::UrgeSettings urge_settings(const Creature& creature) {
    speech::UrgeSettings settings;
    if (LC_EXT(10)) {
        // Row 10: the creature's own talkativeness, inherited.
        settings.talk_trait = speech::talk_trait(
            speech::shared_speech_store(), moniker(creature),
            creature.skeleton().mother_moniker,
            creature.skeleton().father_moniker);
    }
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

std::uint32_t moniker(const Creature& creature) {
    return creature.skeleton().genome_source_filename;
}

speech::SpeechWorld* conversation_world(
    Creature::CreatureSpeechPhraseHost& host) {
    // Row 9 learns names from the board too.
    return LC_EXT(5) || LC_EXT(6) || LC_EXT(9) ? host.speech_world() : nullptr;
}

// Row 9: the names `creature` knows.
std::vector<speech::KnownName>& known_names(const Creature& creature) {
    return speech::shared_speech_store().record(moniker(creature)).names;
}

// Row 9: the name `speaker` would say for `named`, nullptr when it does not
// know it well enough.
const char* name_text(const Creature& speaker, std::uint32_t named) {
    const speech::KnownName* name =
        speech::usable_name(known_names(speaker), named);
    return name == nullptr ? nullptr : name->text.c_str();
}

// Row 9: on the extension's own occasions, the creature it attends to is
// called by name when it knows the name.
void name_attended_creature(Creature& creature, speech::Utterance& utterance,
                            speech::Occasion occasion,
                            Creature::CreatureSpeechPhraseHost& host) {
    if (!LC_EXT(9) || (occasion != speech::Occasion::urge &&
                       occasion != speech::Occasion::conversation)) {
        return;
    }
    const objects::Object* target = creature.motion_link();
    speech::SpeechWorld* world = conversation_world(host);
    if (target == nullptr || world == nullptr) {
        return;
    }
    const Creature* other = world->creature_for_object(*target);
    if (other == nullptr || other == &creature) {
        return;
    }
    const std::uint32_t named = moniker(*other);
    if (name_text(creature, named) != nullptr) {
        speech::name_attended(utterance, named);
    }
}

// Rows 5 and 6: puts what was said on the board, so creatures in earshot
// can take turns, answer, correct or follow it.
void post_to_board(Creature& creature, const speech::Utterance& said,
                   speech::SentenceKind kind, std::uint32_t addressee,
                   speech::SpeechWorld& world) {
    if (kind == speech::SentenceKind::statement && LC_EXT(6) &&
        speech::is_request(said)) {
        kind = speech::SentenceKind::request;
    }
    speech::BoardSentence sentence;
    sentence.speaker = moniker(creature);
    sentence.addressee = addressee;
    sentence.kind = kind;
    const speech::Earshot where = world.earshot(creature);
    sentence.source_x = where.source_x;
    sentence.source_y = where.source_y;
    for (const speech::PlannedWord& word : said.words) {
        const LearnedWordRecord* found = creature.word_record(word.slot);
        if (found == nullptr) {
            continue;
        }
        const LearnedWordRecord& record = *found;
        speech::BoardWord entry;
        entry.slot = word.slot;
        entry.strength = static_cast<std::uint8_t>(
            std::min<std::uint32_t>(record.reinforcement, 0xffu));
        const char* name =
            word.name_of != 0 ? name_text(creature, word.name_of) : nullptr;
        if (name != nullptr) {
            entry.name_of = word.name_of;
            std::snprintf(entry.text.data(), entry.text.size(), "%s", name);
        } else {
            std::snprintf(entry.text.data(), entry.text.size(), "%s",
                          record.recognized_word);
        }
        sentence.words.push_back(entry);
    }
    world.board().post(std::move(sentence), world.now());
}

// Says `utterance`: the text, its teaching events (before and after the
// voice, as native's action phrase queues them) and a trace line.
bool say(Creature& creature, speech::Utterance& utterance,
         const speech::SpeechSnapshot& snapshot, speech::Occasion occasion,
         bool teach_all, int own, Creature::CreatureSpeechPhraseHost& host,
         speech::SentenceKind kind = speech::SentenceKind::statement,
         std::uint32_t addressee = 0) {
    std::array<const char*, speech::kSpokenWordCount> words{};
    for (std::size_t i = 0; i < words.size(); ++i) {
        // Row 11's words exist only while the row is on (word_record).
        const LearnedWordRecord* record = creature.word_record(i);
        words[i] = record == nullptr ? "" : record->response_word;
    }
    name_attended_creature(creature, utterance, occasion, host);
    const std::string text = speech::render_utterance(
        utterance, words, 24,
        [&creature](std::uint32_t named) { return name_text(creature, named); });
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

    if (speech::SpeechWorld* world = conversation_world(host)) {
        post_to_board(creature, utterance, kind, addressee, *world);
    }

    speech::SpeechState& state = creature.speech_state();
    ++state.phrases_said;
    if (LC_EXT(7)) {
        speech::open_praise_window(state.praise, utterance);
    }
    if (utterance.frame == speech::Frame::intent) {
        state.memory.last_spoken_action = snapshot.action;
    }
    return true;
}

// Row 13: shows `thought` in the thought bubble.  No voice, no speech
// event, no board: nobody hears it, and it counts as nothing said.
bool think(Creature& creature, speech::Utterance& thought,
           const speech::SpeechSnapshot& snapshot,
           Creature::CreatureSpeechPhraseHost& host) {
    std::array<const char*, speech::kSpokenWordCount> words{};
    for (std::size_t i = 0; i < words.size(); ++i) {
        const LearnedWordRecord* record = creature.word_record(i);
        words[i] = record == nullptr ? "" : record->response_word;
    }
    const std::string text = speech::render_utterance(
        thought, words, 24, [&creature](std::uint32_t named) -> const char* {
            // Row 9's names only while row 9 is on.
            return LC_EXT(9) ? name_text(creature, named) : nullptr;
        });
    if (text.empty()) {
        return false;
    }
    host.think_text(creature, text);
    char detail[64];
    std::snprintf(detail, sizeof detail, "frame=%s drive=%d object=%d",
                  speech::frame_name(thought.frame), thought.drive,
                  thought.object_category);
    speech::trace_speech(creature, speech::Occasion::dream, text,
                         snapshot.attended_category, detail);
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
    const speech::UrgeSettings settings = urge_settings(*this);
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

    const bool urge_fired = speech::step_urge(state.urge, snapshot,
                                              state.memory, events, settings);
    if (LC_EXT(12)) {
        note_memories(snapshot, phrase_host.speech_world());
    }
    speech::SpeechWorld* world = conversation_world(phrase_host);
    // Rows 5 and 6: what others said lately comes first.  A reply spends
    // the urge as a sentence of its own would.
    const bool replied =
        world != nullptr && listen_to_board(*world, snapshot, phrase_host);

    if (urge_fired && !replied) {
        speech::PlanRequest request;
        request.occasion = speech::Occasion::urge;
        request.own_category = own_category(*this, phrase_host);
        speech::Utterance utterance =
            speech::plan_utterance(snapshot, state.memory, request);
        const speech::Utterance planned = utterance;
        Creature* other = nullptr;
        if (LC_EXT(5) && world != nullptr) {
            other = attended_listener(*world);
        }
        if (LC_EXT(5) && world != nullptr &&
            world->board().floor_taken(moniker(*this), world->earshot(*this),
                                       world->now())) {
            // Someone in earshot is speaking: wait for a turn.
            speech::decline_utterance(state.urge);
        } else if (greet_now(snapshot, planned, other, phrase_host)) {
            // Row 11: "hello Bob" (the urge is spent by greet_now).
        } else if (other != nullptr &&
                   (speech::should_ask(snapshot, planned, state.conversation,
                                       moniker(*other), state.urge.updates) ||
                    (LC_EXT(11) && speech::should_ask_where(snapshot) &&
                     !(state.conversation.has_asked &&
                       state.conversation.asked == moniker(*other) &&
                       state.urge.updates - state.conversation.asked_update <
                           speech::kAskAgainUpdates)))) {
            speech::Utterance question = speech::plan_question();
            const bool knows_name =
                LC_EXT(9) && name_text(*this, moniker(*other)) != nullptr;
            if (LC_EXT(11) && snapshot.extra_words &&
                speech::should_ask_where(snapshot)) {
                question = speech::plan_where_question();  // row 11
            } else if (LC_EXT(11) && LC_EXT(9) && snapshot.extra_words &&
                       !knows_name) {
                question = speech::plan_who_question();  // row 11
            } else if (knows_name) {
                // Row 9: "Bob what".
                question = speech::plan_named_question(
                    phrase_host.attention_record_index(
                        phrase_host.object_for_creature(*other)),
                    moniker(*other));
            }
            const speech::Utterance asked = question;
            if (say(*this, question, snapshot, speech::Occasion::conversation,
                    false, request.own_category, phrase_host,
                    speech::SentenceKind::question, moniker(*other))) {
                state.conversation.has_asked = true;
                speech::note_talk(state.conversation, moniker(*other));
                state.conversation.asked = moniker(*other);
                state.conversation.asked_update = state.urge.updates;
                speech::accept_utterance(state.urge, asked, settings);
            } else {
                speech::decline_utterance(state.urge);
            }
        } else if (speech::worth_saying(state.urge, planned) &&
                   say(*this, utterance, snapshot, speech::Occasion::urge,
                       false, request.own_category, phrase_host)) {
            speech::accept_utterance(state.urge, planned, settings);
        } else {
            speech::decline_utterance(state.urge);
        }
    }
    // Row 12: now and then, when calm, something it remembers.
    if (LC_EXT(12) && !replied && !urge_fired) {
        recall_now(snapshot, phrase_host.speech_world(), phrase_host);
    }
    // Row 7: how the last sentence was taken.
    if (LC_EXT(7)) {
        const speech::Feedback reaction =
            speech::step_praise_window(state.praise, snapshot, state.memory);
        const MultibyteTextApi* text_api = phrase_host.speech_text_api();
        if (reaction == speech::Feedback::praise && text_api != nullptr) {
            for (const std::uint8_t slot : state.praise.slots) {
                strengthen_learned_word(slot, speech::kPraiseStep, *text_api);
            }
        } else if (reaction == speech::Feedback::scold) {
            // Never a weaker word: only a longer pause.
            state.urge.cooldown = std::max(
                state.urge.cooldown,
                speech::urge_cooldown(settings) * speech::kScoldPauseFactor);
        }
    }
    state.phrases_seen_by_urge = state.phrases_said;
    remember(state.memory, snapshot);
}

void Creature::strengthen_learned_word(std::size_t record_index,
                                       std::uint32_t step,
                                       const MultibyteTextApi& text_api) {
    LearnedWordRecord* found = word_record(record_index);  // row 11 too
    if (found == nullptr) {
        return;
    }
    LearnedWordRecord& record = *found;
    if (record.recognized_word[0] == '\0') {
        return;
    }
    const std::uint32_t reinforcement =
        std::min((record.reinforcement & 0xffu) + step, 0xffu);
    record.reinforcement = reinforcement;
    if (reinforcement > 0x4fu) {
        normalize_learned_word_response(record,
                                        kLearnedWordPhonemeSubstitutions,
                                        kLearnedWordPhonemeTableSize, text_api);
    }
    if (reinforcement > 0x9fu) {
        text_api.copy_string(record.response_word, kLearnedWordTextCapacity,
                             record.recognized_word);
    }
}

bool Creature::greet_now(const speech::SpeechSnapshot& snapshot,
                         const speech::Utterance& planned, Creature* other,
                         CreatureSpeechPhraseHost& phrase_host) {
    // Row 11: a creature, or the hand, it has not greeted for a while.
    if (!LC_EXT(11) || !snapshot.extra_words) {
        return false;
    }
    constexpr int kHandCategory = 1;
    std::uint32_t greeted = 0;
    int category = -1;
    std::size_t about = 0;
    if (other != nullptr) {
        greeted = moniker(*other);
        category = phrase_host.attention_record_index(
            phrase_host.object_for_creature(*other));
        const std::uint32_t self = moniker(*this);
        if (other->skeleton().mother_moniker == self ||
            other->skeleton().father_moniker == self) {
            about = speech::kBabySlot;
        } else if (speech::buddy_of(speech_state_.conversation) == greeted) {
            about = speech::kBuddySlot;
        }
    } else if (snapshot.attended_category == kHandCategory) {
        greeted = speech::kHandMoniker;
        category = kHandCategory;
    }
    speech::SpeechState& state = speech_state_;
    if (greeted == 0 ||
        !speech::should_greet(snapshot, planned, state.conversation, greeted,
                              state.urge.updates)) {
        return false;
    }
    speech::Utterance greeting = speech::plan_greeting(category, about);
    if (greeting.empty()) {
        return false;
    }
    const speech::Utterance said = greeting;
    const speech::UrgeSettings settings = urge_settings(*this);
    speech::note_greeting(state.conversation, greeted, state.urge.updates);
    if (say(*this, greeting, snapshot, speech::Occasion::urge, false,
            own_category(*this, phrase_host), phrase_host)) {
        speech::accept_utterance(state.urge, said, settings);
    } else {
        speech::decline_utterance(state.urge);
    }
    return true;
}

Creature* Creature::attended_listener(speech::SpeechWorld& world) {
    // Row 5: the creature it attends to, if it is awake and in earshot.
    if (skeleton_.motion_link == nullptr) {
        return nullptr;
    }
    Creature* other = world.creature_for_object(*skeleton_.motion_link);
    if (other == nullptr || other == this || other->is_dead() ||
        other->skeleton().sleep_indicator_active) {
        return nullptr;
    }
    const speech::Earshot mine = world.earshot(*this);
    const speech::Earshot theirs = world.earshot(*other);
    return speech::within_earshot(mine.source_x, mine.source_y,
                                  theirs.foot_x, theirs.foot_y)
               ? other
               : nullptr;
}

bool Creature::listen_to_board(speech::SpeechWorld& world,
                               const speech::SpeechSnapshot& snapshot,
                               CreatureSpeechPhraseHost& phrase_host) {
    speech::SpeechState& state = speech_state_;
    speech::SpeechBoard& board = world.board();
    const std::uint32_t now = world.now();
    board.expire(now);
    if (snapshot.asleep || snapshot.dead) {
        state.conversation.seen_serial = board.last_serial();
        return false;
    }
    const std::uint32_t self = moniker(*this);
    const speech::Earshot here = world.earshot(*this);
    const int own = own_category(*this, phrase_host);
    // Decided while reading the board, said after it (saying posts to it).
    std::vector<std::pair<std::uint32_t, std::string>> requests;
    std::uint32_t reply_to = 0;
    speech::Utterance reply;
    for (speech::BoardSentence& sentence : board.sentences()) {
        if (sentence.serial <= state.conversation.seen_serial) {
            continue;
        }
        if (now - sentence.tick < speech::kMinReplyTicks) {
            break;  // still being said: look again next time
        }
        state.conversation.seen_serial = sentence.serial;
        if (sentence.speaker == self ||
            now - sentence.tick > speech::kReplyTicks ||
            !speech::within_earshot(sentence.source_x, sentence.source_y,
                                    here.foot_x, here.foot_y)) {
            continue;
        }
        // Row 9: a creature that opens with its own name, said clearly,
        // tells everyone in earshot what it is called.
        if (LC_EXT(9)) {
            const std::string name = speech::own_name_in(sentence);
            if (!name.empty()) {
                speech::hear_name(known_names(*this), sentence.speaker, name);
            }
        }

        std::array<bool, speech::kSpokenWordCount> same{};
        bool named_another = false;
        for (const speech::BoardWord& word : sentence.words) {
            const LearnedWordRecord* own_record = word_record(word.slot);
            if (own_record == nullptr) {
                continue;  // beyond the words it has
            }
            if (word.name_of != 0) {
                // Its name stands for its kind's word, for the one named.
                if (word.name_of == self) {
                    same[word.slot] = true;
                } else {
                    named_another = true;
                }
                continue;
            }
            same[word.slot] = speech::same_word(own_record->recognized_word,
                                                word.text.data());
        }

        // Row 6: a request it knows the words of reaches its native word
        // handler, as words from a creature do; one that names another
        // creature is that one's.
        if (LC_EXT(6) && sentence.kind == speech::SentenceKind::request &&
            !named_another) {
            const std::vector<std::uint8_t> slots =
                speech::request_slots(sentence, snapshot, same);
            if (!slots.empty()) {
                std::string words;
                for (const std::uint8_t slot : slots) {
                    if (!words.empty()) {
                        words += ' ';
                    }
                    words += learned_word_records_[slot].recognized_word;
                }
                requests.emplace_back(sentence.speaker, std::move(words));
            }
        }

        if (!LC_EXT(5) || !reply.empty() || sentence.replied) {
            continue;
        }
        const int where = LC_EXT(11) && snapshot.extra_words
                              ? speech::where_question_category(sentence)
                              : -1;
        if (sentence.kind == speech::SentenceKind::question &&
            sentence.addressee == self && LC_EXT(11) &&
            snapshot.extra_words &&
            (speech::is_who_question(sentence) || where >= 0)) {
            // Row 11: asked "who", it says its name; asked "where food",
            // which way the food it is looking at is from the one who
            // asked.  It answers only from what it attends to itself: a
            // creature that is not looking at such a thing says nothing.
            if (where >= 0) {
                if (snapshot.attended_category == where) {
                    const Creature* asker =
                        world.creature_by_moniker(sentence.speaker);
                    reply = speech::plan_where_answer(
                        where, world.direction_to_attended(
                                   asker != nullptr ? *asker : *this, *this));
                }
            } else {
                reply = speech::plan_name_answer();
            }
            speech::note_talk(state.conversation, sentence.speaker);
        } else if (sentence.kind == speech::SentenceKind::question &&
            sentence.addressee == self) {
            // Asked "what": it says what it is doing, or how it is.
            speech::note_talk(state.conversation, sentence.speaker);
            reply = speech::plan_intent(snapshot);
            if (reply.empty()) {
                speech::PlanRequest request;
                request.occasion = speech::Occasion::conversation;
                request.own_category = own;
                reply = speech::plan_need(snapshot, request);
            }
        } else if (sentence.kind != speech::SentenceKind::question &&
                   state.urge.cooldown == 0) {
            reply = speech::plan_correction(
                speech::correction_slot(sentence, snapshot, same));
        }
        if (!reply.empty()) {
            reply_to = sentence.serial;
            sentence.replied = true;  // one reply to a sentence
        }
    }

    for (const auto& [speaker_moniker, words] : requests) {
        if (Creature* speaker = world.creature_by_moniker(speaker_moniker)) {
            world.hear_request(*this, *speaker, words);
        }
    }
    if (reply_to == 0) {
        return false;
    }
    const speech::Utterance said = reply;
    if (!say(*this, reply, snapshot, speech::Occasion::conversation, false,
             own, phrase_host, speech::SentenceKind::reply)) {
        return false;
    }
    speech::accept_utterance(state.urge, said, urge_settings(*this));
    return true;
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
    const int own = own_category(*this, phrase_host);
    const speech::SpeechSnapshot snapshot = speech::take_speech_snapshot(
        *this, attended_category(*this, phrase_host));
    speech::Utterance utterance = speech::plan_answer(snapshot, heard);
    if (utterance.empty()) {
        return;
    }
    say(*this, utterance, snapshot, speech::Occasion::answer, false, own,
        phrase_host);
}

LearnedWordRecord* Creature::word_record(std::size_t index) {
    if (index < learned_word_records_.size()) {
        return &learned_word_records_[index];
    }
    if (!LC_EXT(11) || !speech::is_extra_word_record(index)) {
        return nullptr;
    }
    const std::uint32_t own = moniker(*this);
    if (own == 0) {
        return nullptr;
    }
    speech::CreatureRecord& record = speech::shared_speech_store().record(own);
    if (!record.has_words) {
        // A creature first met with the extension on starts with a
        // newborn's sounds for the new words, whatever its age.
        speech::babble_extra_words(record.words, own,
                                   skeleton_.classifier_base());
        record.has_words = true;
    }
    return &record.words[index - speech::kFirstExtraWordRecord];
}

const LearnedWordRecord* Creature::word_record(std::size_t index) const {
    return const_cast<Creature*>(this)->word_record(index);
}

// --- Row 12: memories ---------------------------------------------------------

void Creature::note_memories(const speech::SpeechSnapshot& snapshot,
                             speech::SpeechWorld* world) {
    const std::uint32_t own = moniker(*this);
    if (own == 0) {
        return;
    }
    std::vector<speech::Memory>& memories =
        speech::shared_speech_store().record(own).memories;
    if (speech_state_.urge.updates % speech::kFadeUpdates == 0) {
        speech::fade_memories(memories);
    }
    const Creature* other = nullptr;
    if (world != nullptr && motion_link() != nullptr) {
        other = world->creature_for_object(*motion_link());
        if (other == this) {
            other = nullptr;
        }
    }
    const std::uint32_t other_moniker = other != nullptr ? moniker(*other) : 0;
    for (const speech::Memory& event :
         speech::notice_events(snapshot, speech_state_.memory, other_moniker)) {
        speech::remember_event(memories, event);
    }
    // Its own child, seen while it is still a baby: remembered once.
    if (other == nullptr || other_moniker == 0 || other->is_dead() ||
        other->genome_life_stage() != GenomeLifeStage::stage_zero ||
        (other->skeleton().mother_moniker != own &&
         other->skeleton().father_moniker != own)) {
        return;
    }
    for (const speech::Memory& kept : memories) {
        if (kept.kind == speech::MemoryKind::baby &&
            kept.moniker == other_moniker) {
            return;
        }
    }
    speech::Memory baby;
    baby.kind = speech::MemoryKind::baby;
    baby.category = snapshot.attended_category;
    baby.moniker = other_moniker;
    baby.strength = 0xc0;
    speech::remember_event(memories, baby);
}

void Creature::remember_learned_word(std::size_t record_index) {
    const std::uint32_t own = moniker(*this);
    if (!LC_EXT(12) || own == 0 || record_index == speech::kNameSlot ||
        record_index >= speech::kSpokenWordCount) {
        return;
    }
    speech::Memory learned;
    learned.kind = speech::MemoryKind::learned;
    learned.slot = static_cast<std::uint8_t>(record_index);
    learned.strength = 0x80;
    speech::remember_event(speech::shared_speech_store().record(own).memories,
                           learned);
}

bool Creature::recall_now(const speech::SpeechSnapshot& snapshot,
                          speech::SpeechWorld* world,
                          CreatureSpeechPhraseHost& phrase_host) {
    speech::SpeechState& state = speech_state_;
    const speech::UrgeSettings settings = urge_settings(*this);
    const std::uint32_t pause = static_cast<std::uint32_t>(
        speech::urge_cooldown(settings)) * speech::kRecallPauseFactor;
    if (state.recall_after == 0) {
        // Not straight away after a load or a hatching.
        state.recall_after = state.urge.updates + pause;
        return false;
    }
    if (state.urge.updates < state.recall_after || state.urge.cooldown > 0 ||
        !speech::calm_enough(snapshot)) {
        return false;
    }
    const std::uint32_t own = moniker(*this);
    if (own == 0) {
        return false;
    }
    std::vector<speech::Memory>& memories =
        speech::shared_speech_store().record(own).memories;
    const speech::Memory* found = speech::memory_to_tell(memories);
    if (found == nullptr) {
        return false;
    }
    // Someone to tell: another creature in earshot, or the hand it
    // attends to.
    constexpr int kHandCategory = 1;
    if (snapshot.attended_category != kHandCategory &&
        phrase_host.creatures_in_speech_range(*this) <= 0) {
        return false;
    }
    if (world != nullptr && LC_EXT(5) &&
        world->board().floor_taken(own, world->earshot(*this), world->now())) {
        return false;
    }
    speech::Memory& memory = memories[static_cast<std::size_t>(
        found - memories.data())];
    state.recall_after = state.urge.updates + pause;
    ++memory.told;
    speech::Utterance utterance = speech::plan_recall(memory, snapshot);
    if (utterance.empty()) {
        return false;
    }
    const speech::Utterance planned = utterance;
    if (!say(*this, utterance, snapshot, speech::Occasion::recall, false,
             own_category(*this, phrase_host), phrase_host)) {
        return false;
    }
    speech::accept_utterance(state.urge, planned, settings);
    return true;
}

void Creature::update_sleep_talk(CreatureSpeechPhraseHost& phrase_host) {
    speech::SpeechState& state = speech_state_;
    speech::SleepTalkState& sleep = state.sleep_talk;
    if (!state.random_seeded) {
        state.random.seed(skeleton_.genome_source_filename);
        state.random_seeded = true;
    }
    const speech::SpeechSnapshot snapshot = speech::take_speech_snapshot(
        *this, attended_category(*this, phrase_host));
    if (!snapshot.asleep && !snapshot.dead) {
        // Awake: the strong moments of its day.
        std::uint32_t other_moniker = 0;
        speech::SpeechWorld* world = phrase_host.speech_world();
        if (world != nullptr && motion_link() != nullptr) {
            const Creature* other = world->creature_for_object(*motion_link());
            if (other != nullptr && other != this) {
                other_moniker = moniker(*other);
            }
        }
        if (sleep.attending != motion_link()) {
            sleep.attending = motion_link();
            sleep.attention_drives = snapshot.drives;
        }
        speech::keep_day_moment(
            sleep.day, speech::notice_day_moment(snapshot, other_moniker,
                                                 sleep.attention_drives));
    }
    const int pause = speech::urge_cooldown(urge_settings(*this));
    if (!speech::step_sleep_talk(sleep, snapshot.asleep, snapshot.dead, pause,
                                 state.random)) {
        return;
    }
    const std::uint32_t own = moniker(*this);
    std::vector<speech::Memory>* memories =
        LC_EXT(12) && own != 0
            ? &speech::shared_speech_store().record(own).memories
            : nullptr;
    int moment = -1;
    int memory = -1;
    speech::choose_thought(sleep, memories, moment, memory);
    speech::Utterance thought;
    if (memory >= 0) {
        const speech::Memory& chosen =
            (*memories)[static_cast<std::size_t>(memory)];
        thought = speech::plan_memory_thought(chosen, snapshot);
        // Thought of once a sleep, said or not; telling it awake (row 12)
        // is not spent by dreaming of it.
        sleep.dreamt.push_back(chosen);
    } else if (moment >= 0) {
        thought = speech::plan_moment_thought(
            sleep.day[static_cast<std::size_t>(moment)], snapshot);
        sleep.day.erase(sleep.day.begin() + moment);
    }
    if (!thought.empty() && think(*this, thought, snapshot, phrase_host)) {
        ++sleep.thoughts;
    }
}

bool Creature::dreamed_instinct(speech::DreamedInstinct& out) const {
    const InstinctRuntimeState& dreams = instinct_runtime_state_;
    if (dreams.dream_countdown == 0 || dreams.instinct_count == 0) {
        return false;
    }
    const brain::Instinct& instinct = dreams.instincts[0];
    if (instinct.dream_step_index == 0) {
        return false;
    }
    out = speech::DreamedInstinct{};
    if (instinct.decision_lobe_neuron_index < 16) {
        out.action = static_cast<int>(instinct.decision_lobe_neuron_index);
    }
    for (std::size_t i = 0; i < instinct.replay_lobe_indices.size(); ++i) {
        if (instinct.replay_lobe_indices[i] ==
                static_cast<std::uint32_t>(brain::StandardLobeIndex::drive) &&
            instinct.replay_neuron_indices[i] < speech::kDriveCount) {
            out.drive = static_cast<int>(instinct.replay_neuron_indices[i]);
            break;
        }
    }
    // Rewarded or punished: whether its chemical feeds the decision lobe's
    // reward or punishment input, through the creature's own receptors.
    if (brain_ == nullptr || biochemistry_ == nullptr) {
        return true;
    }
    const brain::Lobe& decision = brain_->lobe(
        static_cast<std::uint32_t>(brain::StandardLobeIndex::decision));
    const speech::ReinforcementChannels channels =
        speech::identify_reinforcement_channels(decision);
    if (channels.known()) {
        const std::uint8_t* reward = &decision.chemical_inputs()[
            static_cast<std::size_t>(channels.reward)];
        const std::uint8_t* punishment = &decision.chemical_inputs()[
            static_cast<std::size_t>(channels.punishment)];
        for (const biochemistry::ReceptorRecord& receptor :
             biochemistry_->receptor_records()) {
            if (receptor.target_locus == nullptr ||
                receptor.chemical_index != instinct.dream_chemical_index) {
                continue;
            }
            if (receptor.target_locus == reward) {
                out.verdict = 1;
            } else if (receptor.target_locus == punishment) {
                out.verdict = -1;
            }
        }
    }
    return true;
}

void Creature::think_of_dream(CreatureSpeechPhraseHost& phrase_host) {
    // Once the instinct's chemical has been given (dream steps 0x23..0x27),
    // at its first such step.
    constexpr std::uint32_t kAfterFirstChemicalStep = 0x24;
    speech::SleepTalkState& sleep = speech_state_.sleep_talk;
    speech::DreamedInstinct instinct;
    if (!is_asleep() || is_dead() || !speech::may_think_of_instinct(sleep) ||
        !dreamed_instinct(instinct) ||
        instinct_runtime_state_.instincts[0].dream_step_index !=
            kAfterFirstChemicalStep) {
        return;
    }
    const speech::SpeechSnapshot snapshot = speech::take_speech_snapshot(
        *this, attended_category(*this, phrase_host));
    speech::Utterance thought = speech::plan_instinct_thought(instinct, snapshot);
    if (!thought.empty() && think(*this, thought, snapshot, phrase_host)) {
        sleep.instinct_thought = true;
        ++sleep.thoughts;
    }
}

}  // namespace creatures1::creatures
