#pragma once

#include <array>

namespace csdstudio::core {

// OpenGL blend factors as written to CSD <BlendFunc Src=".." Dst=".." /> and
// consumed by cocos2d-x (cocos/platform/CCGL.h exposes the same GL_* values).
// Src and Dst share this one enumeration.
struct BlendFactorInfo {
    int value;
    const char* name;
};

inline constexpr int kGL_ZERO = 0;
inline constexpr int kGL_ONE = 1;
inline constexpr int kGL_SRC_COLOR = 768;
inline constexpr int kGL_ONE_MINUS_SRC_COLOR = 769;
inline constexpr int kGL_SRC_ALPHA = 770;
inline constexpr int kGL_ONE_MINUS_SRC_ALPHA = 771;
inline constexpr int kGL_DST_ALPHA = 772;
inline constexpr int kGL_ONE_MINUS_DST_ALPHA = 773;
inline constexpr int kGL_DST_COLOR = 774;
inline constexpr int kGL_ONE_MINUS_DST_COLOR = 775;
inline constexpr int kGL_SRC_ALPHA_SATURATE = 776;
inline constexpr int kGL_CONSTANT_COLOR = 32769;
inline constexpr int kGL_ONE_MINUS_CONSTANT_COLOR = 32770;
inline constexpr int kGL_CONSTANT_ALPHA = 32771;
inline constexpr int kGL_ONE_MINUS_CONSTANT_ALPHA = 32772;

inline constexpr std::array<BlendFactorInfo, 15> kBlendFactors = {{
    {kGL_ZERO, "GL_ZERO"},
    {kGL_ONE, "GL_ONE"},
    {kGL_SRC_COLOR, "GL_SRC_COLOR"},
    {kGL_ONE_MINUS_SRC_COLOR, "GL_ONE_MINUS_SRC_COLOR"},
    {kGL_SRC_ALPHA, "GL_SRC_ALPHA"},
    {kGL_ONE_MINUS_SRC_ALPHA, "GL_ONE_MINUS_SRC_ALPHA"},
    {kGL_DST_ALPHA, "GL_DST_ALPHA"},
    {kGL_ONE_MINUS_DST_ALPHA, "GL_ONE_MINUS_DST_ALPHA"},
    {kGL_DST_COLOR, "GL_DST_COLOR"},
    {kGL_ONE_MINUS_DST_COLOR, "GL_ONE_MINUS_DST_COLOR"},
    {kGL_SRC_ALPHA_SATURATE, "GL_SRC_ALPHA_SATURATE"},
    {kGL_CONSTANT_COLOR, "GL_CONSTANT_COLOR"},
    {kGL_ONE_MINUS_CONSTANT_COLOR, "GL_ONE_MINUS_CONSTANT_COLOR"},
    {kGL_CONSTANT_ALPHA, "GL_CONSTANT_ALPHA"},
    {kGL_ONE_MINUS_CONSTANT_ALPHA, "GL_ONE_MINUS_CONSTANT_ALPHA"},
}};

// Defaults from cocos2d-x BlendFunc::ALPHA_PREMULTIPLIED = {1, 771}.
inline constexpr int kBlendSrcDefault = kGL_ONE;
inline constexpr int kBlendDstDefault = kGL_ONE_MINUS_SRC_ALPHA;

} // namespace csdstudio::core
