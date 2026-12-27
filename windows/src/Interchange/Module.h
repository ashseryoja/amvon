#pragma once
#include "Core/Feature.h"

namespace amvon {
/// What this module adds is registered in `activate`, see Module.cpp.
std::unique_ptr<FeatureModule> makeInterchange();
}
