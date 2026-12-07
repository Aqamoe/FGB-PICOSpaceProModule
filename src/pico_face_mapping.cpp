#include "pico_face_mapping.hpp"

#include <cmath>

namespace pico_face {
namespace {

float Clamp01(float value) {
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

// 连续过渡曲线。edge0 > edge1 时曲线反向，用来表达"低于阈值才成立"的门控：
//   SmoothStep(0.30, 0.12, 0.05) -> 1.0   唇压很轻
//   SmoothStep(0.30, 0.12, 0.40) -> 0.0   唇压很实
float SmoothStep(float edge0, float edge1, float value) {
    const float t = Clamp01((value - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

void Put(const TargetSet& targets, FgbFrameSlot* slot, Target target, float value) {
    const std::int32_t index = targets[target];
    if (index < 0 || static_cast<std::uint32_t>(index) >= slot->shape_count ||
        static_cast<std::uint32_t>(index) >= FGB_MAX_SHAPES) {
        return;
    }
    slot->shapes[index] = Clamp01(value);
    slot->shape_valid[index] = 1;
}

void ApplyExpressions(const Weights& weights, const TargetSet& targets, FgbFrameSlot* slot,
                      float& smooth_mouth_left, float& smooth_mouth_right) {
    const auto p = [&weights](BlendShape shape) { return Weight(weights, shape); };
    const auto put = [&targets, slot](Target target, float value) {
        Put(targets, slot, target, value);
    };

    // 眉
    const float brow_inner_up = p(BlendShape::BrowInnerUp);
    put(Target::BrowInnerUpLeft, brow_inner_up);
    put(Target::BrowInnerUpRight, brow_inner_up);
    put(Target::BrowOuterUpLeft, p(BlendShape::BrowOuterUpL));
    put(Target::BrowOuterUpRight, p(BlendShape::BrowOuterUpR));
    const float brow_down_left = p(BlendShape::BrowDownL);
    const float brow_down_right = p(BlendShape::BrowDownR);
    put(Target::BrowLowererLeft, brow_down_left);
    put(Target::BrowPinchLeft, brow_down_left);
    put(Target::BrowLowererRight, brow_down_right);
    put(Target::BrowPinchRight, brow_down_right);

    // 眼周表情
    put(Target::EyeSquintLeft, p(BlendShape::EyeSquintL));
    put(Target::EyeSquintRight, p(BlendShape::EyeSquintR));
    put(Target::EyeWideLeft, p(BlendShape::EyeWideL));
    put(Target::EyeWideRight, p(BlendShape::EyeWideR));

    // 下颌
    const float jaw_open = p(BlendShape::JawOpen);
    const float roll_lower = p(BlendShape::MouthRollLower);
    put(Target::JawOpen, jaw_open);
    put(Target::JawLeft, p(BlendShape::JawLeft));
    put(Target::JawRight, p(BlendShape::JawRight));
    put(Target::JawForward, p(BlendShape::JawForward));
    put(Target::MouthClosed, p(BlendShape::MouthClose));

    // 脸颊。Space Pro 的 CheekPuff 已经是独立通道，直接镜像到左右。
    // 原实现用嘴角偏移把鼓腮"挪"到对侧，会把说话时的嘴角动作误判成鼓腮；
    // 那个机制依赖 MouthLeft/MouthRight 的平滑值，本模块不再使用。
    (void)smooth_mouth_left;
    (void)smooth_mouth_right;
    put(Target::CheekSquintLeft, p(BlendShape::CheekSquintL));
    put(Target::CheekSquintRight, p(BlendShape::CheekSquintR));
    const float cheek_puff = p(BlendShape::CheekPuff);
    put(Target::CheekPuffLeft, cheek_puff);
    put(Target::CheekPuffRight, cheek_puff);

    // 鼻
    put(Target::NoseSneerLeft, p(BlendShape::NoseSneerL));
    put(Target::NoseSneerRight, p(BlendShape::NoseSneerR));

    // 嘴唇
    put(Target::MouthUpperUpLeft, p(BlendShape::MouthUpperUpL));
    put(Target::MouthUpperUpRight, p(BlendShape::MouthUpperUpR));
    put(Target::MouthLowerDownLeft, p(BlendShape::MouthLowerDownL));
    put(Target::MouthLowerDownRight, p(BlendShape::MouthLowerDownR));

    // 皱眉：直接透传。原实现的两条改写（JawOpen > 0.1 折半、MouthRollLower > 0.2 时
    // ×2.5 再加 roll）是给 PICO 4 的系数耦合做的补偿，在新固件上会把真实皱眉削掉。
    put(Target::MouthFrownLeft, p(BlendShape::MouthFrownL));
    put(Target::MouthFrownRight, p(BlendShape::MouthFrownR));

    put(Target::MouthDimpleLeft, p(BlendShape::MouthDimpleL));
    put(Target::MouthDimpleRight, p(BlendShape::MouthDimpleR));
    put(Target::MouthUpperLeft, p(BlendShape::MouthLeft));
    put(Target::MouthLowerLeft, p(BlendShape::MouthLeft));
    put(Target::MouthUpperRight, p(BlendShape::MouthRight));
    put(Target::MouthLowerRight, p(BlendShape::MouthRight));
    put(Target::MouthPressLeft, p(BlendShape::MouthPressL));
    put(Target::MouthPressRight, p(BlendShape::MouthPressR));
    put(Target::MouthRaiserLower, p(BlendShape::MouthShrugLower));
    put(Target::MouthRaiserUpper, p(BlendShape::MouthShrugUpper));

    // 微笑。保留"减去下唇内卷"这一步（PICO 的 Smile 与 RollLower 有串扰），
    // 但不再对左侧多减一次：原实现里左侧 Slant 一共减了两次 roll_lower，
    // 同一帧左右嘴角会被拉开，本次改成两侧同构。
    const float smile_left = p(BlendShape::MouthSmileL) - roll_lower;
    const float smile_right = p(BlendShape::MouthSmileR) - roll_lower;
    if (roll_lower < 0.2f) {
        put(Target::MouthCornerPullLeft, smile_left);
        put(Target::MouthCornerSlantLeft, smile_left);
        put(Target::MouthCornerPullRight, smile_right);
        put(Target::MouthCornerSlantRight, smile_right);
    } else {
        put(Target::MouthCornerPullLeft, 0.0f);
        put(Target::MouthCornerSlantLeft, 0.0f);
        put(Target::MouthCornerPullRight, 0.0f);
        put(Target::MouthCornerSlantRight, 0.0f);
    }

    put(Target::MouthStretchLeft, p(BlendShape::MouthStretchL));
    put(Target::MouthStretchRight, p(BlendShape::MouthStretchR));

    // 唇形。PICO 的 MouthFunnel 长期偏低报告，真正做 "o" 型时往往只体现为 MouthPucker。
    // 原实现用 `pucker > 0.3 && press < 0.2` 的硬开关把 Pucker 顶到 Funnel：阈值两侧跳变，
    // 而且替代期间 Pucker 仍然满值，等于同一条肌肉被驱动两次。这里换成同一条连续曲线：
    //
    //   amount  = smoothstep(0.15, 0.35, pucker)  嘟得越明显，越可能是在做 Funnel
    //   release = smoothstep(0.30, 0.12, press)   唇压越轻，越可能是在做 Funnel
    //   w       = amount * release                0 -> 1 连续过渡
    //   funnel_out = lerp(funnel, pucker, w)
    //   pucker_out = pucker * (1 - w)
    //
    // 两个端点与原实现一致：w = 0 时 Funnel 取原值、Pucker 满值；
    // w = 1 时 Funnel 取 Pucker、Pucker 归零。中间是线性插值，没有台阶。
    // 另外 funnel_out + pucker_out = pucker + (1 - w) * funnel，
    // 所以"替代"只是在两个出口之间搬运同一份幅度，不会把总量做大。
    const float pucker = p(BlendShape::MouthPucker);
    const float funnel_raw = p(BlendShape::MouthFunnel);
    const float amount = SmoothStep(0.15f, 0.35f, pucker);

    const float w_left = amount * SmoothStep(0.30f, 0.12f, p(BlendShape::MouthPressL));
    const float w_right = amount * SmoothStep(0.30f, 0.12f, p(BlendShape::MouthPressR));

    const float funnel_left = funnel_raw + (pucker - funnel_raw) * w_left;
    const float funnel_right = funnel_raw + (pucker - funnel_raw) * w_right;
    const float pucker_left = pucker * (1.0f - w_left);
    const float pucker_right = pucker * (1.0f - w_right);

    put(Target::LipFunnelUpperLeft, funnel_left);
    put(Target::LipFunnelUpperRight, funnel_right);
    put(Target::LipFunnelLowerLeft, funnel_left);
    put(Target::LipFunnelLowerRight, funnel_right);

    put(Target::LipPuckerUpperLeft, pucker_left);
    put(Target::LipPuckerUpperRight, pucker_right);
    put(Target::LipPuckerLowerLeft, pucker_left);
    put(Target::LipPuckerLowerRight, pucker_right);

    const float roll_upper = p(BlendShape::MouthRollUpper);
    put(Target::LipSuckUpperLeft, roll_upper);
    put(Target::LipSuckUpperRight, roll_upper);
    put(Target::LipSuckLowerLeft, roll_lower);
    put(Target::LipSuckLowerRight, roll_lower);

    put(Target::TongueOut, p(BlendShape::TongueOut));
}

void SetGazeDirection(float x, float y, float (&direction)[3]) {
    const float length = std::sqrt(x * x + y * y + 1.0f);
    direction[0] = x / length;
    direction[1] = y / length;
    direction[2] = -1.0f / length;
}

void ApplyEyes(const Weights& weights, FgbFrameSlot* slot) {
    const auto p = [&weights](BlendShape shape) { return Weight(weights, shape); };

    // 睁眼度直接取反眨眼权重；方向由四向 look 权重合成，正前方 (0,0,-1) 是合法结果。
    slot->left_eye.openness = Clamp01(1.0f - p(BlendShape::EyeBlinkL));
    slot->left_eye.openness_confidence = 1.0f;
    slot->left_eye.gaze_confidence = 0.6f;
    SetGazeDirection(p(BlendShape::EyeLookInL) - p(BlendShape::EyeLookOutL),
                     p(BlendShape::EyeLookUpL) - p(BlendShape::EyeLookDownL),
                     slot->left_eye.gaze_dir);

    slot->right_eye.openness = Clamp01(1.0f - p(BlendShape::EyeBlinkR));
    slot->right_eye.openness_confidence = 1.0f;
    slot->right_eye.gaze_confidence = 0.6f;
    SetGazeDirection(p(BlendShape::EyeLookOutR) - p(BlendShape::EyeLookInR),
                     p(BlendShape::EyeLookUpR) - p(BlendShape::EyeLookDownR),
                     slot->right_eye.gaze_dir);
}

} // namespace

std::size_t ResolveTargets(const FgbHostServices& host, TargetSet& targets) {
    std::size_t resolved = 0;
    for (std::size_t i = 0; i < kTargetCount; ++i) {
        targets.index[i] = host.shape_index(host.ctx, kTargetNames[i]);
        if (targets.index[i] >= 0) {
            ++resolved;
        }
    }
    return resolved;
}

void WriteFrame(const Weights& weights, const TargetSet& targets, FgbFrameSlot* slot,
                float& smooth_mouth_left, float& smooth_mouth_right) {
    constexpr std::uint32_t kAttributesEnd =
        static_cast<std::uint32_t>(offsetof(FgbFrameSlot, attributes) + sizeof(std::uint64_t));
    constexpr std::uint32_t kShapesEnd =
        static_cast<std::uint32_t>(offsetof(FgbFrameSlot, shape_valid) + FGB_MAX_SHAPES);
    constexpr std::uint32_t kEyesEnd = static_cast<std::uint32_t>(
        offsetof(FgbFrameSlot, right_eye) + sizeof(FgbEyeAttributes));

    if (slot->struct_size < kAttributesEnd) {
        return;
    }

    std::uint64_t attributes = 0;
    if (slot->struct_size >= kShapesEnd) {
        attributes |= FGB_ATTR_EXPRESSION;
    }
    if (slot->struct_size >= kEyesEnd) {
        attributes |= FGB_ATTR_LEFT_OPENNESS | FGB_ATTR_RIGHT_OPENNESS |
                      FGB_ATTR_LEFT_GAZE | FGB_ATTR_RIGHT_GAZE;
    }
    slot->attributes = attributes;

    if (slot->struct_size >= kShapesEnd) {
        ApplyExpressions(weights, targets, slot, smooth_mouth_left, smooth_mouth_right);
    }
    if (slot->struct_size >= kEyesEnd) {
        ApplyEyes(weights, slot);
    }
}

} // namespace pico_face
