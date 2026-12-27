#pragma once

namespace amvon {

class AppContext;

/// The window “Screens”, its settings page, the menu of Looks in the bar and the entries of the menu “Screens” that lead there.
/// `OutputController` and `LookController` must exist already.
void addSetupPages(AppContext *context);

} // namespace amvon
