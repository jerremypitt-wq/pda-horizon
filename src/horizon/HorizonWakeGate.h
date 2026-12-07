#pragma once

// Backward-compatible Horizon name for the shared wake gesture state machine.
// Hermes will use the same pda::common::TouchWakeGate through its own adapter.
#include "common/TouchWakeGate.h"

using HorizonWakeGate = pda::common::TouchWakeGate;
