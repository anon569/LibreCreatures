#pragma once

#include <string>

namespace creatures1::objects {
class Object;
}

namespace creatures1::platform {

class C1WindowsDocument;

// Not native (docs/extensions.md, row 11): the learning computer's second
// page in the running game.  brain/word_page.hpp holds the page's words,
// pictures and key; this finds the computer in the world, gives it the
// page and the key, turns the page when the key is clicked, and keeps the
// page shown and the words typed over the page's own in the speech store.

// Forgets the computers of the world that was (a world opened or made).
void reset_word_pages();

// Once a world tick: sets the computers up the first time the row is on,
// takes the pages away again when it is turned off, and plays the short
// show that follows a turn of the page.
void tick_word_pages(C1WindowsDocument& document);

// A hand click on `hit` at a world point: true when it was the page key,
// which then turned the page.
bool take_word_page_click(C1WindowsDocument& document,
                          creatures1::objects::Object& hit, int world_x,
                          int world_y);

// Puts the page shown and the typed words in the speech store, to be
// saved with the world.
void record_word_pages(C1WindowsDocument& document);

}  // namespace creatures1::platform
