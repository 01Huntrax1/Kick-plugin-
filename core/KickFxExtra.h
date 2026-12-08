// Cetanu: the extra layer effects (delay, modulation, reverbs, saturators, granular, spectral, ...).
// Internal to the core: KickRack.cpp forwards every effect type after Clipper to this file.
#pragma once
#include "KickCore.h"

namespace kf
{
namespace fxextra
{
constexpr int kFirst = (int) FxType::Delay;                 // first extra type
constexpr int kCount = (int) FxType::Count - kFirst;

const FxTypeInfo& info (FxType t);
std::string paramText (FxType t, int mode, int param, float normalised);
void setDefaults (FxSlot& s);
void run (const FxSlot& s, std::vector<float>& buf, double sampleRate);
} // namespace fxextra
} // namespace kf
