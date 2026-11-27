#include "csd2csb/TimelineSerializer.h"

#include <cstdlib>
#include <iostream>
#include <vector>
#include "csd2csb/XmlUtils.h"

using namespace flatbuffers;

namespace csd2csb {

namespace {
constexpr const char* kPropVisibleForFrame = "VisibleForFrame";
constexpr const char* kPropPosition        = "Position";
constexpr const char* kPropScale           = "Scale";
constexpr const char* kPropRotationSkew    = "RotationSkew";
constexpr const char* kPropCColor          = "CColor";
constexpr const char* kPropFileData        = "FileData";
constexpr const char* kPropFrameEvent      = "FrameEvent";
constexpr const char* kPropAlpha           = "Alpha";
constexpr const char* kPropAnchorPoint     = "AnchorPoint";
constexpr const char* kPropZOrder          = "ZOrder";
constexpr const char* kPropActionValue     = "ActionValue";
constexpr const char* kPropBlendValue      = "BlendFunc";
} // namespace

bool TimelineSerializer::isSupportedProperty(const std::string& property) {
    return property == kPropVisibleForFrame ||
           property == kPropPosition ||
           property == kPropScale ||
           property == kPropRotationSkew ||
           property == kPropCColor ||
           property == kPropFileData ||
           property == kPropFrameEvent ||
           property == kPropAlpha ||
           property == kPropAnchorPoint ||
           property == kPropZOrder ||
           property == kPropActionValue ||
           property == kPropBlendValue;
}

Offset<NodeAction> TimelineSerializer::createNodeAction(const tinyxml2::XMLElement* elem) {
    int duration = 0;
    float speed = 0.0f;
    std::string currentAnimationName;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "Duration") {
            duration = std::atoi(value.c_str());
        } else if (name == "Speed") {
            speed = static_cast<float>(std::atof(value.c_str()));
        } else if (name == "ActivedAnimationName") {
            currentAnimationName = value;
        }
    }

    std::vector<Offset<TimeLine>> timelines;
    for (const auto* tlElem = elem->FirstChildElement(); tlElem; tlElem = tlElem->NextSiblingElement()) {
        Offset<TimeLine> tl = createTimeLine(tlElem);
        if (tl.o != 0) {
            timelines.push_back(tl);
        }
    }

    auto& fb = ctx_.builder();
    return CreateNodeAction(fb,
                            duration,
                            speed,
                            fb.CreateVector(timelines),
                            fb.CreateString(currentAnimationName));
}

Offset<AnimationInfo> TimelineSerializer::createAnimationInfo(const tinyxml2::XMLElement* elem) {
    std::string infoName;
    int startIndex = 0;
    int endIndex = 0;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "Name") {
            infoName = value;
        } else if (name == "StartIndex") {
            startIndex = std::atoi(value.c_str());
        } else if (name == "EndIndex") {
            endIndex = std::atoi(value.c_str());
        }
    }

    auto& fb = ctx_.builder();
    return CreateAnimationInfo(fb, fb.CreateString(infoName), startIndex, endIndex);
}

Offset<TimeLine> TimelineSerializer::createTimeLine(const tinyxml2::XMLElement* elem) {
    int actionTag = 0;
    std::string property;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "ActionTag") {
            actionTag = std::atoi(value.c_str());
        } else if (name == "Property") {
            property = value;
        }
    }

    if (!isSupportedProperty(property)) {
        std::cerr << "[csd2csb] Warning: skipping unsupported timeline property: " << property << "\n";
        return Offset<TimeLine>(0);
    }

    auto& fb = ctx_.builder();
    std::vector<Offset<Frame>> frames;
    for (const auto* frameElem = elem->FirstChildElement(); frameElem; frameElem = frameElem->NextSiblingElement()) {
        Offset<Frame> frame;
        if (property == kPropVisibleForFrame) {
            frame = CreateFrame(fb, 0, 0, 0, 0, 0, 0, createBoolFrame(frameElem));
        } else if (property == kPropPosition) {
            frame = CreateFrame(fb, createPointFrame(frameElem));
        } else if (property == kPropScale || property == kPropRotationSkew || property == kPropAnchorPoint) {
            frame = CreateFrame(fb, 0, createScaleFrame(frameElem));
        } else if (property == kPropCColor) {
            frame = CreateFrame(fb, 0, 0, createColorFrame(frameElem));
        } else if (property == kPropFileData) {
            frame = CreateFrame(fb, 0, 0, 0, createTextureFrame(frameElem));
        } else if (property == kPropFrameEvent) {
            frame = CreateFrame(fb, 0, 0, 0, 0, createEventFrame(frameElem));
        } else if (property == kPropAlpha || property == kPropZOrder) {
            frame = CreateFrame(fb, 0, 0, 0, 0, 0, createIntFrame(frameElem));
        } else if (property == kPropActionValue) {
            frame = CreateFrame(fb, 0, 0, 0, 0, 0, 0, 0, createInnerActionFrame(frameElem));
        } else if (property == kPropBlendValue) {
            frame = CreateFrame(fb, 0, 0, 0, 0, 0, 0, 0, 0, createBlendFrame(frameElem));
        }
        frames.push_back(frame);
    }

    return CreateTimeLine(fb, fb.CreateString(property), actionTag, fb.CreateVector(frames));
}

Offset<PointFrame> TimelineSerializer::createPointFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    Vec2 position;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "X") position.x = static_cast<float>(std::atof(value.c_str()));
        else if (name == "Y") position.y = static_cast<float>(std::atof(value.c_str()));
        else if (name == "FrameIndex") frameIndex = std::atoi(value.c_str());
        else if (name == "Tween") tween = (value == "True");
    }

    Position fPos(position.x, position.y);
    return CreatePointFrame(ctx_.builder(), frameIndex, tween, &fPos, createEasingData(elem->FirstChildElement()));
}

Offset<ScaleFrame> TimelineSerializer::createScaleFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    Vec2 scale;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "X") scale.x = static_cast<float>(std::atof(value.c_str()));
        else if (name == "Y") scale.y = static_cast<float>(std::atof(value.c_str()));
        else if (name == "FrameIndex") frameIndex = std::atoi(value.c_str());
        else if (name == "Tween") tween = (value == "True");
    }

    Scale fScale(scale.x, scale.y);
    return CreateScaleFrame(ctx_.builder(), frameIndex, tween, &fScale, createEasingData(elem->FirstChildElement()));
}

Offset<ColorFrame> TimelineSerializer::createColorFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    Color3B color;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "FrameIndex") frameIndex = std::atoi(value.c_str());
        else if (name == "Tween") tween = (value == "True");
    }

    for (const auto* child = elem->FirstChildElement(); child; child = child->NextSiblingElement()) {
        color = XmlUtils::readColor3B(child, color);
    }

    Color fColor(255, color.r, color.g, color.b);
    // Deliberately passes FirstChildElement() to match upstream FlatBuffersSerialize binary behavior.
    return CreateColorFrame(ctx_.builder(), frameIndex, tween, &fColor, createEasingData(elem->FirstChildElement()));
}

Offset<TextureFrame> TimelineSerializer::createTextureFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    ResourceRef res;
    std::string texture;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "FrameIndex") frameIndex = std::atoi(value.c_str());
        else if (name == "Tween") tween = (value == "True");
    }

    for (const auto* child = elem->FirstChildElement(); child; child = child->NextSiblingElement()) {
        for (const auto* attr = child->FirstAttribute(); attr; attr = attr->Next()) {
            std::string name = attr->Name();
            std::string value = attr->Value();
            if (name == "Path") {
                res.path = value;
            } else if (name == "Type") {
                res.resourceType = ctx_.getResourceType(value);
            } else if (name == "Plist") {
                res.plistFile = value;
                texture = value;
            }
        }
        if (res.resourceType == 1) {
            ctx_.trackPlistTexture(texture);
        }
    }

    // Deliberately passes FirstChildElement() to match upstream FlatBuffersSerialize binary behavior.
    return CreateTextureFrame(ctx_.builder(),
                              frameIndex,
                              tween,
                              ctx_.createResourceData(res),
                              createEasingData(elem->FirstChildElement()));
}

Offset<EventFrame> TimelineSerializer::createEventFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    std::string value;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string attrVal = attr->Value();
        if (name == "Value") value = attrVal;
        else if (name == "FrameIndex") frameIndex = std::atoi(attrVal.c_str());
        else if (name == "Tween") tween = (attrVal == "True");
    }

    auto& fb = ctx_.builder();
    return CreateEventFrame(fb, frameIndex, tween, fb.CreateString(value), createEasingData(elem->FirstChildElement()));
}

Offset<IntFrame> TimelineSerializer::createIntFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    int value = 0;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string attrVal = attr->Value();
        if (name == "Value") value = std::atoi(attrVal.c_str());
        else if (name == "FrameIndex") frameIndex = std::atoi(attrVal.c_str());
        else if (name == "Tween") tween = (attrVal == "True");
    }

    return CreateIntFrame(ctx_.builder(), frameIndex, tween, value, createEasingData(elem->FirstChildElement()));
}

Offset<BoolFrame> TimelineSerializer::createBoolFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    bool value = true;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string attrVal = attr->Value();
        if (name == "Value") value = (attrVal == "True");
        else if (name == "FrameIndex") frameIndex = std::atoi(attrVal.c_str());
        else if (name == "Tween") tween = (attrVal == "True");
    }

    return CreateBoolFrame(ctx_.builder(), frameIndex, tween, value, createEasingData(elem->FirstChildElement()));
}

Offset<InnerActionFrame> TimelineSerializer::createInnerActionFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    int innerActionType = 0;
    std::string currentAnimationName;
    int singleFrameIndex = 0;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string attrVal = attr->Value();
        if (name == "InnerActionType") {
            if (attrVal == "LoopAction") innerActionType = 0;
            else if (attrVal == "NoLoopAction") innerActionType = 1;
            else if (attrVal == "SingleFrame") innerActionType = 2;
        } else if (name == "CurrentAniamtionName") {
            currentAnimationName = attrVal;
        } else if (name == "SingleFrameIndex") {
            singleFrameIndex = std::atoi(attrVal.c_str());
        } else if (name == "FrameIndex") {
            frameIndex = std::atoi(attrVal.c_str());
        } else if (name == "Tween") {
            tween = (attrVal == "True");
        }
    }

    auto& fb = ctx_.builder();
    return CreateInnerActionFrame(fb,
                                  frameIndex,
                                  tween,
                                  innerActionType,
                                  fb.CreateString(currentAnimationName),
                                  singleFrameIndex,
                                  createEasingData(elem->FirstChildElement()));
}

Offset<BlendFrame> TimelineSerializer::createBlendFrame(const tinyxml2::XMLElement* elem) {
    int frameIndex = 0;
    bool tween = true;
    int32_t src = kBlendSrcDefault;
    int32_t dst = kBlendDstDefault;

    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        std::string name = attr->Name();
        std::string value = attr->Value();
        if (name == "FrameIndex") frameIndex = std::atoi(value.c_str());
        else if (name == "Tween") tween = (value == "True");
        else if (name == "Src") src = std::atoi(value.c_str());
        else if (name == "Dst") dst = std::atoi(value.c_str());
    }

    Offset<EasingData> easingData;
    flatbuffers::BlendFunc blendFunc(src, dst);
    return CreateBlendFrame(ctx_.builder(), frameIndex, tween, &blendFunc, easingData);
}

Offset<EasingData> TimelineSerializer::createEasingData(const tinyxml2::XMLElement* elem) {
    if (!elem) {
        return 0;
    }

    int type = -1;
    for (const auto* attr = elem->FirstAttribute(); attr; attr = attr->Next()) {
        if (std::string(attr->Name()) == "Type") {
            type = std::atoi(attr->Value());
            break;
        }
    }

    std::vector<flatbuffers::Position> points;
    const tinyxml2::XMLElement* pointsElem = elem->FirstChildElement();
    if (pointsElem) {
        for (const auto* ptElem = pointsElem->FirstChildElement(); ptElem; ptElem = ptElem->NextSiblingElement()) {
            Vec2 pt = XmlUtils::readPointXY(ptElem);
            points.emplace_back(pt.x, pt.y);
        }
    }

    auto& fb = ctx_.builder();
    return CreateEasingData(fb, type, fb.CreateVectorOfStructs(points));
}

} // namespace csd2csb
