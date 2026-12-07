#include "pico_face_mapping.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
    if (!condition) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

bool Near(float a, float b) {
    return std::fabs(a - b) < 1e-4f;
}

pico_face::TargetSet IdentityTargets() {
    pico_face::TargetSet targets;
    for (std::size_t i = 0; i < pico_face::kTargetCount; ++i) {
        targets.index[i] = static_cast<std::int32_t>(i);
    }
    return targets;
}

FgbFrameSlot MakeSlot() {
    FgbFrameSlot slot{};
    slot.struct_size = sizeof(FgbFrameSlot);
    slot.abi_version = FGB_MODULE_ABI_V2;
    slot.shape_count = static_cast<std::uint32_t>(pico_face::kTargetCount);
    return slot;
}

std::size_t IndexOf(pico_face::Target target) {
    return static_cast<std::size_t>(target);
}

float ShapeOf(const FgbFrameSlot& slot, pico_face::Target target) {
    return slot.shapes[IndexOf(target)];
}

void Set(pico_face::Weights& weights, pico_face::BlendShape shape, float value) {
    weights[static_cast<std::size_t>(shape)] = value;
}

void TestExpressionAndEyes() {
    using namespace pico_face;

    Weights weights{};
    Set(weights, BlendShape::JawOpen, 0.5f);
    Set(weights, BlendShape::EyeBlinkL, 0.75f);
    Set(weights, BlendShape::EyeLookInL, 0.5f);
    Set(weights, BlendShape::EyeLookUpL, 0.5f);
    Set(weights, BlendShape::MouthSmileL, 0.7f);
    Set(weights, BlendShape::MouthSmileR, 0.7f);

    FgbFrameSlot slot = MakeSlot();
    float smooth_left = 0.0f;
    float smooth_right = 0.0f;
    WriteFrame(weights, IdentityTargets(), &slot, smooth_left, smooth_right);

    Check((slot.attributes & FGB_ATTR_EXPRESSION) != 0, "attributes: expression");
    Check((slot.attributes & FGB_ATTR_LEFT_OPENNESS) != 0, "attributes: left openness");
    Check((slot.attributes & FGB_ATTR_RIGHT_OPENNESS) != 0, "attributes: right openness");
    Check((slot.attributes & FGB_ATTR_LEFT_GAZE) != 0, "attributes: left gaze");
    Check((slot.attributes & FGB_ATTR_RIGHT_GAZE) != 0, "attributes: right gaze");
    Check((slot.attributes & FGB_ATTR_HEAD) == 0, "attributes: 不声明头姿");
    Check((slot.attributes & FGB_ATTR_POINT_VIEWPORT) == 0, "attributes: 不声明视口点");

    Check(slot.shape_valid[IndexOf(Target::JawOpen)] != 0, "JawOpen: valid");
    Check(Near(ShapeOf(slot, Target::JawOpen), 0.5f), "JawOpen: 0.5");
    Check(Near(ShapeOf(slot, Target::MouthClosed), 0.0f), "MouthClosed: 0");

    Check(Near(slot.left_eye.openness, 0.25f), "左眼 openness = 1 - blink");
    Check(Near(slot.right_eye.openness, 1.0f), "右眼 openness = 1");

    const float length = std::sqrt(0.5f * 0.5f + 0.5f * 0.5f + 1.0f);
    Check(Near(slot.left_eye.gaze_dir[0], 0.5f / length), "左眼 gaze x");
    Check(Near(slot.left_eye.gaze_dir[1], 0.5f / length), "左眼 gaze y");
    Check(Near(slot.left_eye.gaze_dir[2], -1.0f / length), "左眼 gaze z");
    Check(Near(slot.right_eye.gaze_dir[0], 0.0f), "右眼 gaze x = 0");
    Check(Near(slot.right_eye.gaze_dir[2], -1.0f), "右眼 gaze z = -1");

    Check(Near(ShapeOf(slot, Target::MouthCornerPullLeft), 0.7f), "左嘴角上提");
    Check(Near(ShapeOf(slot, Target::MouthCornerSlantLeft), 0.7f), "左嘴角斜拉");
    Check(Near(ShapeOf(slot, Target::MouthCornerPullRight), 0.7f), "右嘴角上提");
}

void TestClamping() {
    using namespace pico_face;

    Weights weights{};
    Set(weights, BlendShape::BrowInnerUp, 2.0f);
    Set(weights, BlendShape::MouthFrownL, -1.0f);

    FgbFrameSlot slot = MakeSlot();
    float smooth_left = 0.0f;
    float smooth_right = 0.0f;
    WriteFrame(weights, IdentityTargets(), &slot, smooth_left, smooth_right);

    Check(Near(ShapeOf(slot, Target::BrowInnerUpLeft), 1.0f), "超上限被夹到 1");
    Check(Near(ShapeOf(slot, Target::MouthFrownLeft), 0.0f), "负值被夹到 0");
}

// 皱眉必须是纯线性：不再被 JawOpen 折半，也不再被 MouthRollLower 放大。
void TestFrownIsLinear() {
    using namespace pico_face;

    Weights weights{};
    Set(weights, BlendShape::JawOpen, 0.6f);
    Set(weights, BlendShape::MouthFrownL, 0.8f);
    Set(weights, BlendShape::MouthFrownR, 0.5f);

    FgbFrameSlot slot = MakeSlot();
    float smooth_left = 0.0f;
    float smooth_right = 0.0f;
    WriteFrame(weights, IdentityTargets(), &slot, smooth_left, smooth_right);

    Check(Near(ShapeOf(slot, Target::MouthFrownLeft), 0.8f), "皱眉线性：张嘴时也不折半");
    Check(Near(ShapeOf(slot, Target::MouthFrownRight), 0.5f), "皱眉线性：左右各走各的");

    Weights rolled{};
    Set(rolled, BlendShape::MouthRollLower, 0.3f);
    Set(rolled, BlendShape::MouthFrownL, 0.8f);

    FgbFrameSlot rolled_slot = MakeSlot();
    float s1 = 0.0f;
    float s2 = 0.0f;
    WriteFrame(rolled, IdentityTargets(), &rolled_slot, s1, s2);

    Check(Near(ShapeOf(rolled_slot, Target::MouthFrownLeft), 0.8f),
          "皱眉线性：下唇内卷不再放大皱眉");
}

// 微笑左右同构：左侧斜拉不再多减一次 roll_lower。
void TestSmileIsSymmetric() {
    using namespace pico_face;

    Weights weights{};
    Set(weights, BlendShape::MouthRollLower, 0.1f);
    Set(weights, BlendShape::MouthSmileL, 0.8f);
    Set(weights, BlendShape::MouthSmileR, 0.8f);

    FgbFrameSlot slot = MakeSlot();
    float smooth_left = 0.0f;
    float smooth_right = 0.0f;
    WriteFrame(weights, IdentityTargets(), &slot, smooth_left, smooth_right);

    const float pull_left = ShapeOf(slot, Target::MouthCornerPullLeft);
    const float slant_left = ShapeOf(slot, Target::MouthCornerSlantLeft);
    Check(Near(pull_left, 0.7f), "左嘴角上提 = smile - roll");
    Check(Near(slant_left, 0.7f), "左嘴角斜拉不再多减一次");
    Check(Near(pull_left, slant_left), "左右嘴角同构：Pull 与 Slant 相等");
    Check(Near(ShapeOf(slot, Target::MouthCornerPullRight), 0.7f), "右嘴角上提 = smile - roll");
    Check(Near(ShapeOf(slot, Target::MouthCornerSlantRight), 0.7f), "右嘴角斜拉与他侧一致");

    // 下唇内卷过大时整体归零，这条门控保持不变。
    Weights rolled{};
    Set(rolled, BlendShape::MouthRollLower, 0.25f);
    Set(rolled, BlendShape::MouthSmileL, 0.9f);
    FgbFrameSlot rolled_slot = MakeSlot();
    float s1 = 0.0f;
    float s2 = 0.0f;
    WriteFrame(rolled, IdentityTargets(), &rolled_slot, s1, s2);
    Check(Near(ShapeOf(rolled_slot, Target::MouthCornerPullLeft), 0.0f),
          "roll >= 0.2 时嘴角上提归零");
    Check(Near(ShapeOf(rolled_slot, Target::MouthCornerSlantLeft), 0.0f),
          "roll >= 0.2 时嘴角斜拉归零");
}

// 鼓腮按嘴角偏移分流：明显歪嘴时叠到被拉开的那一侧。
void TestCheekPuffSplit() {
    using namespace pico_face;

    Weights weights{};
    Set(weights, BlendShape::CheekPuff, 0.5f);
    Set(weights, BlendShape::MouthLeft, 1.0f);

    FgbFrameSlot slot = MakeSlot();
    float smooth_left = 0.0f;
    float smooth_right = 0.0f;
    WriteFrame(weights, IdentityTargets(), &slot, smooth_left, smooth_right);

    Check(Near(smooth_left, 0.5f), "嘴角平滑：第一帧取一半");
    Check(Near(ShapeOf(slot, Target::CheekPuffLeft), 0.5f), "左脸颊 = puff");
    Check(Near(ShapeOf(slot, Target::CheekPuffRight), 1.0f), "右脸颊 = puff + 嘴角差");

    // 没有明显歪嘴时两侧都只取 puff。
    Weights even{};
    Set(even, BlendShape::CheekPuff, 0.4f);
    Set(even, BlendShape::MouthLeft, 0.3f);
    Set(even, BlendShape::MouthRight, 0.28f);
    FgbFrameSlot even_slot = MakeSlot();
    float flat_left = 0.0f;
    float flat_right = 0.0f;
    WriteFrame(even, IdentityTargets(), &even_slot, flat_left, flat_right);
    Check(Near(ShapeOf(even_slot, Target::CheekPuffLeft), 0.4f), "嘴角接近时左脸只取 puff");
    Check(Near(ShapeOf(even_slot, Target::CheekPuffRight), 0.4f), "嘴角接近时右脸只取 puff");

    // 鼓腮很小时不触发分流，避免噪声被嘴角动作放大。
    Weights tiny{};
    Set(tiny, BlendShape::CheekPuff, 0.08f);
    Set(tiny, BlendShape::MouthLeft, 0.9f);
    FgbFrameSlot tiny_slot = MakeSlot();
    float t1 = 0.0f;
    float t2 = 0.0f;
    WriteFrame(tiny, IdentityTargets(), &tiny_slot, t1, t2);
    Check(Near(ShapeOf(tiny_slot, Target::CheekPuffRight), 0.08f), "puff <= 0.1 时不分流");
}

// 唇形：0.3 硬阈值换成连续插值，两端行为不变，中间不跳变。
void TestLipCrossfade() {
    using namespace pico_face;

    float smooth_left = 0.0f;
    float smooth_right = 0.0f;

    // 端点一：唇压很实 -> 不替代，Funnel 取原值、Pucker 满值。
    Weights pressed{};
    Set(pressed, BlendShape::MouthPucker, 0.6f);
    Set(pressed, BlendShape::MouthFunnel, 0.2f);
    Set(pressed, BlendShape::MouthPressL, 0.5f);
    Set(pressed, BlendShape::MouthPressR, 0.5f);
    FgbFrameSlot pressed_slot = MakeSlot();
    WriteFrame(pressed, IdentityTargets(), &pressed_slot, smooth_left, smooth_right);
    Check(Near(ShapeOf(pressed_slot, Target::LipFunnelUpperLeft), 0.2f), "压唇时 Funnel 不替代");
    Check(Near(ShapeOf(pressed_slot, Target::LipPuckerUpperLeft), 0.6f), "压唇时 Pucker 满值");

    // 端点二：嘟嘴明显且唇压很轻 -> 全额替代，Pucker 归零。
    Weights open{};
    Set(open, BlendShape::MouthPucker, 0.6f);
    Set(open, BlendShape::MouthFunnel, 0.2f);
    FgbFrameSlot open_slot = MakeSlot();
    WriteFrame(open, IdentityTargets(), &open_slot, smooth_left, smooth_right);
    Check(Near(ShapeOf(open_slot, Target::LipFunnelUpperLeft), 0.6f), "松唇嘟嘴时 Funnel 取 Pucker");
    Check(Near(ShapeOf(open_slot, Target::LipPuckerUpperLeft), 0.0f), "替代时 Pucker 让位");
    Check(Near(ShapeOf(open_slot, Target::LipFunnelLowerLeft), 0.6f), "同侧上下唇一致");

    // 总量守恒：Funnel + Pucker 不超过 pucker + (1-w)*funnel。
    const float total = ShapeOf(open_slot, Target::LipFunnelUpperLeft) +
                        ShapeOf(open_slot, Target::LipPuckerUpperLeft);
    Check(Near(total, 0.6f), "替代不放大总幅度");

    // 左右独立：唇压只在一侧时，另一侧仍走 Pucker。
    Weights half{};
    Set(half, BlendShape::MouthPucker, 0.6f);
    Set(half, BlendShape::MouthFunnel, 0.2f);
    Set(half, BlendShape::MouthPressR, 0.5f);
    FgbFrameSlot half_slot = MakeSlot();
    WriteFrame(half, IdentityTargets(), &half_slot, smooth_left, smooth_right);
    Check(Near(ShapeOf(half_slot, Target::LipFunnelUpperLeft), 0.6f), "左唇松 -> 左 Funnel 取 Pucker");
    Check(Near(ShapeOf(half_slot, Target::LipFunnelUpperRight), 0.2f), "右唇压 -> 右 Funnel 不变");
    Check(Near(ShapeOf(half_slot, Target::LipPuckerUpperLeft), 0.0f), "左 Pucker 让位");
    Check(Near(ShapeOf(half_slot, Target::LipPuckerUpperRight), 0.6f), "右 Pucker 满值");

    // 跨过原阈值不再跳变。
    Weights below{};
    Set(below, BlendShape::MouthPucker, 0.30f);
    FgbFrameSlot below_slot = MakeSlot();
    WriteFrame(below, IdentityTargets(), &below_slot, smooth_left, smooth_right);

    Weights above{};
    Set(above, BlendShape::MouthPucker, 0.31f);
    FgbFrameSlot above_slot = MakeSlot();
    WriteFrame(above, IdentityTargets(), &above_slot, smooth_left, smooth_right);

    const float step = std::fabs(ShapeOf(above_slot, Target::LipFunnelUpperLeft) -
                                 ShapeOf(below_slot, Target::LipFunnelUpperLeft));
    Check(step < 0.05f, "阈值附近 Funnel 连续，无台阶");
}

void TestShapeCountGuard() {
    using namespace pico_face;

    Weights weights{};
    Set(weights, BlendShape::JawOpen, 0.5f);

    FgbFrameSlot slot = MakeSlot();
    slot.shape_count = 13; // 只允许写到 JawOpen（12）
    float smooth_left = 0.0f;
    float smooth_right = 0.0f;
    WriteFrame(weights, IdentityTargets(), &slot, smooth_left, smooth_right);

    Check(slot.shape_valid[IndexOf(Target::JawOpen)] != 0, "shape_count 内：JawOpen 写入");
    Check(slot.shape_valid[IndexOf(Target::MouthDimpleLeft)] == 0, "shape_count 外：跳过");
    Check((slot.attributes & FGB_ATTR_EXPRESSION) != 0, "attributes：仍声明表情");
}

void TestStructSizeGuards() {
    using namespace pico_face;

    Weights weights{};
    Set(weights, BlendShape::JawOpen, 0.5f);
    float smooth_left = 0.0f;
    float smooth_right = 0.0f;

    FgbFrameSlot tiny{};
    tiny.struct_size = 16;
    WriteFrame(weights, IdentityTargets(), &tiny, smooth_left, smooth_right);
    Check(tiny.attributes == 0, "旧宿主：连 attributes 都没有时不写");

    FgbFrameSlot shapes_only{};
    shapes_only.struct_size = static_cast<std::uint32_t>(
        offsetof(FgbFrameSlot, right_eye) + sizeof(FgbEyeAttributes) - 1);
    shapes_only.shape_count = static_cast<std::uint32_t>(kTargetCount);
    WriteFrame(weights, IdentityTargets(), &shapes_only, smooth_left, smooth_right);
    Check((shapes_only.attributes & FGB_ATTR_EXPRESSION) != 0, "只有形状区：声明表情");
    Check((shapes_only.attributes & FGB_ATTR_LEFT_OPENNESS) == 0, "只有形状区：不声明眼睛");
    Check(shapes_only.left_eye.openness == 0.0f, "只有形状区：不写眼睛");
}

} // namespace

int main() {
    TestExpressionAndEyes();
    TestClamping();
    TestFrownIsLinear();
    TestSmileIsSymmetric();
    TestCheekPuffSplit();
    TestLipCrossfade();
    TestShapeCountGuard();
    TestStructSizeGuards();

    if (g_failures == 0) {
        std::printf("全部映射测试通过\n");
        return 0;
    }
    std::printf("%d 项失败\n", g_failures);
    return 1;
}
