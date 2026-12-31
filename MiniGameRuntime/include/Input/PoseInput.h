#pragma once

#include <string>
#include "Math/Vec2.h"

struct PoseSample {
    int timeMs;
    float wristX;
    bool valid;
};

bool TryParsePoseSample(
    const std::string& line,
    PoseSample& result
);

float SmoothWristX(
    float previousX,
    float currentX
);

bool IsInStopZone(float wristX);

Vec2 MapWristXToDirection(float wristX);