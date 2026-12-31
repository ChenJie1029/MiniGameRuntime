#include "Input/PoseInput.h"

#include <algorithm>
#include <sstream>

constexpr float POSE_LEFT_EDGE = 0.4f;
constexpr float POSE_RIGHT_EDGE = 0.6f;
constexpr float POSE_FULL_SPEED_DISTANCE = 0.2f;

bool TryParsePoseSample(const std::string& line, PoseSample& result) {
    std::istringstream ss(line); // 创建一个输入流ss

    int timeMs{}; // 接收时间
    char comma1{}; // 接收第一个分隔符
    float wristX{}; // 接收小数
    char comma2{}; // 接收第二个分隔符
    int validFlag{}; // 接收有效标记 0或1

    if (!(ss >> timeMs >> comma1 >> wristX >> comma2 >> validFlag)) { // 每次读取一项，并按从左到右的顺序进行
        return false;
    }

    if (comma1 != ',' || comma2 != ',') {
        return false;
    }

    if (validFlag != 0 && validFlag != 1) {
        return false;
    }

    result.timeMs = timeMs;
    result.wristX = wristX;
    result.valid = (validFlag == 1); // 判断标记是不是1

    return true;
}

float SmoothWristX(float previousX, float currentX) {
    constexpr float alpha = 0.5f;
    float difference = currentX - previousX;

    return previousX + difference * alpha;
}

bool IsInStopZone(float wristX) {
    return wristX >= POSE_LEFT_EDGE &&
        wristX <= POSE_RIGHT_EDGE;
}

Vec2 MapWristXToDirection(float wristX) {

    if (wristX < POSE_LEFT_EDGE) {
        float distance = POSE_LEFT_EDGE - wristX;

        float strength =
            distance / POSE_FULL_SPEED_DISTANCE;

        strength = std::clamp(strength, 0.0f, 1.0f);

        return Vec2{ -strength, 0.0f };
    }

    if (wristX > POSE_RIGHT_EDGE) {
        float distance = wristX - POSE_RIGHT_EDGE;

        float strength =
            distance / POSE_FULL_SPEED_DISTANCE;

        strength = std::clamp(strength, 0.0f, 1.0f);

        return Vec2{ strength, 0.0f };
    }

    return Vec2{ 0.0f, 0.0f };
}