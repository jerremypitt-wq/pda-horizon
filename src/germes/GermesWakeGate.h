#pragma once

// Backward-compatible Hermes name for the same shared wake gesture machine
// used by Horizon. Board-specific touch sampling remains in GermesDisplay.
#include "common/TouchWakeGate.h"

#ifdef GERMES_UI
using GermesWakeGate = pda::common::TouchWakeGate;
#endif
