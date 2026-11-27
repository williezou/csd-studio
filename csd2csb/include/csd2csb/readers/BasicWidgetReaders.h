#pragma once

#include "csd2csb/readers/IOptionsReader.h"

namespace csd2csb {

class ButtonReader final : public WidgetOptionsReader {
public:
    flatbuffers::Offset<flatbuffers::Table> createOptions(
        const tinyxml2::XMLElement* objectData,
        SerializeContext& ctx) const override;
};

class CheckBoxReader final : public WidgetOptionsReader {
public:
    flatbuffers::Offset<flatbuffers::Table> createOptions(
        const tinyxml2::XMLElement* objectData,
        SerializeContext& ctx) const override;
};

class ImageViewReader final : public WidgetOptionsReader {
public:
    flatbuffers::Offset<flatbuffers::Table> createOptions(
        const tinyxml2::XMLElement* objectData,
        SerializeContext& ctx) const override;
};

class LoadingBarReader final : public WidgetOptionsReader {
public:
    flatbuffers::Offset<flatbuffers::Table> createOptions(
        const tinyxml2::XMLElement* objectData,
        SerializeContext& ctx) const override;
};

class SliderReader final : public WidgetOptionsReader {
public:
    flatbuffers::Offset<flatbuffers::Table> createOptions(
        const tinyxml2::XMLElement* objectData,
        SerializeContext& ctx) const override;
};

} // namespace csd2csb
