#pragma once

namespace creatures1::platform {

// Not native: View > Keep display awake.  While on, the display does not
// turn off, the screen saver does not start and the computer does not go to
// sleep for want of input.  Call from the main thread: Windows keeps the
// request with the thread that made it, and drops it when that thread ends.
void keep_display_awake(bool on);

} // namespace creatures1::platform
