// SPDX-License-Identifier: GPL-2.0-only
#pragma once

struct Iz2sLaunchButtons {
    bool armed;
    bool left_only;
    bool both_bumpers;
};

inline Iz2sLaunchButtons iz2sSelectButtons(bool standard_override,
                                           bool primary, bool right, bool left) {
    return {primary || (standard_override && (right || left)),
            standard_override && left && !right,
            standard_override && left && right};
}

// Prefer the explicit recovery chord, then R (the normal IZ2S shortcut),
// then L. Never combine button states from different controllers.
inline unsigned iz2sButtonPriority(Iz2sLaunchButtons buttons) {
    return !buttons.armed ? 0u : buttons.both_bumpers ? 3u :
           buttons.left_only ? 1u : 2u;
}

// IZ2S-private launch preference. One fresh HEN input sample publishes at
// most one value; the game-role loader consumes it once. This chooses a
// frontend in one resident HEN, never a second HEN or LayeredFS instance.
class Iz2sFrontendChoice {
  public:
    void capture(bool left_only, bool both_bumpers = false) {
        pending_ = true;
        left_only_ = left_only;
        both_bumpers_ = both_bumpers;
    }
    unsigned take() {
        const unsigned value = pending_ ? (both_bumpers_ ? 2u :
                               left_only_ ? 1u : 0u) : 0u;
        reset();
        return value;
    }
    void reset() {
        pending_ = false;
        left_only_ = false;
        both_bumpers_ = false;
    }

  private:
    bool pending_ = false;
    bool left_only_ = false;
    bool both_bumpers_ = false;
};
