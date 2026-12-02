#pragma once

// LibreExtensions: Options > LibreExtensions, a checklist of LibreCreatures'
// own extensions (src/c1/common/extensions.hpp, docs/extensions.md) and
// their settings, which the player can change while the game runs.  Backed
// by libreextensions.ini.

#include <afxwin.h>

namespace creatures1::platform {

// Modal; `parent` is the main frame.  Applies every change (and rewrites
// libreextensions.ini) on OK; Cancel leaves the running game as it was.
void show_extensions_dialog(CWnd* parent);

} // namespace creatures1::platform
