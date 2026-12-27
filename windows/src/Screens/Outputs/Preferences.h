#pragma once
#include "Core/Models.h"

namespace amvon {

/// Settings/screens-preferences.json, the same as on the Mac.
struct ScreensPreferences {
    bool turnsOnAudience = false, turnsOnStage = false;
    /// Keys on an output window: Escape turns outputs off, arrows and Space change slides.
    bool controlsSlidesFromOutputs = true;
    bool hasStartingLayouts = false;
    std::optional<QUuid> lookID;
    std::optional<LookSpec> editedLook;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("turnsOnAudience", s.turnsOnAudience); v("turnsOnStage", s.turnsOnStage); v("controlsSlidesFromOutputs", s.controlsSlidesFromOutputs);
        v("hasStartingLayouts", s.hasStartingLayouts); v("lookID", s.lookID); v("editedLook", s.editedLook);
    }
    bool operator==(const ScreensPreferences &) const = default;
};

} // namespace amvon
