#include <cassert>
#include "../source/iz2s_frontend_choice.hpp"

int main() {
    const auto right = iz2sSelectButtons(true, true, true, false);
    assert(right.armed && !right.left_only && !right.both_bumpers);
    const auto left = iz2sSelectButtons(true, false, false, true);
    assert(left.armed && left.left_only && !left.both_bumpers);
    const auto both = iz2sSelectButtons(true, true, true, true);
    assert(both.armed && !both.left_only && both.both_bumpers);
    const auto customRight = iz2sSelectButtons(false, false, true, false);
    const auto customLeft = iz2sSelectButtons(false, false, false, true);
    assert(!customRight.armed && !customLeft.armed);
    const auto customPrimary = iz2sSelectButtons(false, true, false, false);
    assert(customPrimary.armed && !customPrimary.left_only);
    assert(iz2sButtonPriority(customRight) == 0);
    assert(iz2sButtonPriority(left) < iz2sButtonPriority(right));
    assert(iz2sButtonPriority(right) < iz2sButtonPriority(both));
    assert(iz2sButtonPriority(customPrimary) == iz2sButtonPriority(right));
    Iz2sFrontendChoice choice;
    assert(choice.take() == 0);
    choice.capture(false);
    assert(choice.take() == 0);
    choice.capture(true);
    assert(choice.take() == 1);
    assert(choice.take() == 0);
    choice.capture(true);
    choice.reset();
    assert(choice.take() == 0);
    choice.capture(true);
    choice.capture(false);
    assert(choice.take() == 0);
    choice.capture(false, true);
    assert(choice.take() == 2);
    choice.capture(true, true);
    assert(choice.take() == 2);
    assert(choice.take() == 0);
}
