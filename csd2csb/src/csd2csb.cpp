// csd2csb: Standalone macOS CSD (Cocos Studio XML) -> CSB (FlatBuffers) compiler
// Faithfully ports cocos2d-x 3.17 FlatBuffersSerialize & WidgetReaders without GL/Director runtime dependencies.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "tinyxml2.h"
#include "flatbuffers/flatbuffers.h"
#include "flatbuffers/util.h"
#include "CSParseBinary_generated.h"

using namespace flatbuffers;

namespace csd2csb {

static const char* Property_VisibleForFrame = "VisibleForFrame";
static const char* Property_Position        = "Position";
static const char* Property_Scale           = "Scale";
static const char* Property_RotationSkew    = "RotationSkew";
static const char* Property_CColor          = "CColor";
static const char* Property_FileData        = "FileData";
static const char* Property_FrameEvent      = "FrameEvent";
static const char* Property_Alpha           = "Alpha";
static const char* Property_AnchorPoint     = "AnchorPoint";
static const char* Property_ZOrder          = "ZOrder";
static const char* Property_ActionValue     = "ActionValue";
static const char* Property_BlendValue      = "BlendFunc";

static const char* P_Layout_PositionPercentXEnabled = "PositionPercentXEnabled";
static const char* P_Layout_PositionPercentYEnabled = "PositionPercentYEnabled";
static const char* P_Layout_PercentWidthEnable      = "PercentWidthEnabled";
static const char* P_Layout_PercentHeightEnable     = "PercentHeightEnabled";
static const char* P_Layout_StretchWidthEnable      = "StretchWidthEnable";
static const char* P_Layout_StretchHeightEnable     = "StretchHeightEnable";
static const char* P_Layout_HorizontalEdge          = "HorizontalEdge";
static const char* P_Layout_VerticalEdge            = "VerticalEdge";
static const char* P_Layout_LeftMargin              = "LeftMargin";
static const char* P_Layout_RightMargin             = "RightMargin";
static const char* P_Layout_TopMargin               = "TopMargin";
static const char* P_Layout_BottomMargin            = "BottomMargin";

// GL blend constants from cocos2d-x ccTypes.h (BlendFunc::ALPHA_PREMULTIPLIED = {1, 771})
static const int32_t CC_GL_ONE                 = 1;
static const int32_t CC_GL_ONE_MINUS_SRC_ALPHA = 771;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
    Vec2() = default;
    Vec2(float xx, float yy) : x(xx), y(yy) {}
};

struct Size {
    float width = 0.0f;
    float height = 0.0f;
    Size() = default;
    Size(float w, float h) : width(w), height(h) {}
};

struct Rect {
    Vec2 origin;
    Size size;
    Rect() = default;
    Rect(float x, float y, float w, float h) : origin(x, y), size(w, h) {}
};

struct Color3B {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    Color3B() = default;
    Color3B(uint8_t rr, uint8_t gg, uint8_t bb) : r(rr), g(gg), b(bb) {}
};

struct Color4B {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 0;
    Color4B() = default;
    Color4B(uint8_t rr, uint8_t gg, uint8_t bb, uint8_t aa) : r(rr), g(gg), b(bb), a(aa) {}
    static Color4B BLACK() { return Color4B(0, 0, 0, 255); }
};

static inline bool strToBool(const std::string& v) {
    return (v == "True" || v == "true" || v == "1");
}

class Serializer {
public:
    bool isSimulator = false;
    std::string csdVersion = "2.1.0.0";
    FlatBufferBuilder* builder = nullptr;
    std::vector<Offset<String>> textures;
    std::vector<Offset<String>> texturePngs;

    ~Serializer() {
        deleteBuilder();
    }

    void deleteBuilder() {
        if (builder) {
            builder->Clear();
            delete builder;
            builder = nullptr;
        }
    }

    int getResourceType(const std::string& key) const {
        if (key == "Normal" || key == "Default") {
            return 0;
        }
        if (isSimulator) {
            if (key == "MarkedSubImage") {
                return 0;
            }
        }
        return 1;
    }

    static std::string getGUIClassName(const std::string& name) {
        if (name == "Panel") return "Layout";
        if (name == "TextArea") return "Text";
        if (name == "TextButton") return "Button";
        if (name == "Label") return "Text";
        if (name == "LabelAtlas") return "TextAtlas";
        if (name == "LabelBMFont") return "TextBMFont";
        return name;
    }

    std::string serializeWithXMLFile(const std::string& xmlFileName,
                                     const std::string& flatbuffersFileName) {
        std::ifstream ifs(xmlFileName, std::ios::binary);
        if (!ifs) {
            return ".csd file does not exist: " + xmlFileName;
        }
        std::string content((std::istreambuf_iterator<char>(ifs)),
                            std::istreambuf_iterator<char>());

        tinyxml2::XMLDocument document;
        if (document.Parse(content.c_str()) != tinyxml2::XML_SUCCESS) {
            return "Failed to parse XML: " + xmlFileName;
        }

        const tinyxml2::XMLElement* rootElement = document.RootElement();
        if (!rootElement) {
            return "Missing root XML element in: " + xmlFileName;
        }

        const tinyxml2::XMLElement* element = rootElement->FirstChildElement();
        bool serializeEnabled = false;
        std::string rootType = "";

        while (element) {
            if (std::strcmp("PropertyGroup", element->Name()) == 0) {
                const tinyxml2::XMLAttribute* attribute = element->FirstAttribute();
                while (attribute && std::strcmp("Version", attribute->Name()) != 0) {
                    attribute = attribute->Next();
                }
                if (attribute) {
                    csdVersion = attribute->Value();
                }
                csdVersion = "2.1.0.0";
            }

            if (std::strcmp("Content", element->Name()) == 0) {
                const tinyxml2::XMLAttribute* attribute = element->FirstAttribute();
                if (!attribute) {
                    serializeEnabled = true;
                    rootType = "NodeObjectData";
                }
            }

            if (serializeEnabled) {
                break;
            }

            const tinyxml2::XMLElement* child = element->FirstChildElement();
            if (child) {
                element = child;
            } else {
                element = element->NextSiblingElement();
            }
        }

        if (!serializeEnabled) {
            return "No serializable <Content> element found in: " + xmlFileName;
        }

        deleteBuilder();
        builder = new FlatBufferBuilder();
        textures.clear();
        texturePngs.clear();

        Offset<NodeTree> nodeTree;
        Offset<NodeAction> action;
        std::vector<Offset<AnimationInfo>> animationInfos;

        const tinyxml2::XMLElement* child = element->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "Animation") {
                action = createNodeAction(child);
            } else if (name == "ObjectData") {
                const tinyxml2::XMLElement* objectData = child;
                auto nameElem = objectData->FirstAttribute();
                while (nameElem) {
                    if (std::strcmp("ctype", nameElem->Name()) == 0) {
                        rootType = nameElem->Value();
                        break;
                    } else {
                        nameElem = nameElem->Next();
                    }
                }
                if (rootType == "GameNodeObjectData" || rootType == "GameLayerObjectData") {
                    rootType = "NodeObjectData";
                }
                nodeTree = createNodeTree(objectData, rootType);
            } else if (name == "AnimationList") {
                const tinyxml2::XMLElement* animationinfoElement = child->FirstChildElement();
                while (animationinfoElement) {
                    animationInfos.push_back(createAnimationInfo(animationinfoElement));
                    animationinfoElement = animationinfoElement->NextSiblingElement();
                }
            }
            child = child->NextSiblingElement();
        }

        auto csparsebinary = CreateCSParseBinary(*builder,
                                                 builder->CreateString(csdVersion),
                                                 builder->CreateVector(textures),
                                                 builder->CreateVector(texturePngs),
                                                 nodeTree,
                                                 action,
                                                 builder->CreateVector(animationInfos));
        builder->Finish(csparsebinary);

        textures.clear();
        texturePngs.clear();

        bool saved = flatbuffers::SaveFile(
            flatbuffersFileName.c_str(),
            reinterpret_cast<const char*>(builder->GetBufferPointer()),
            builder->GetSize(),
            true);
        deleteBuilder();

        if (!saved) {
            return "Couldn't save file: " + flatbuffersFileName;
        }
        return "";
    }

    // ============================================================================
    // NodeTree dispatch
    // ============================================================================
    Offset<NodeTree> createNodeTree(const tinyxml2::XMLElement* objectData,
                                    std::string classType) {
        std::string classname = classType.substr(0, classType.find("ObjectData"));

        Offset<Options> options;
        std::vector<Offset<NodeTree>> children;

        if (classname == "ProjectNode") {
            options = CreateOptions(*builder, createProjectNodeOptions(objectData));
        } else if (classname == "SimpleAudio") {
            options = CreateOptions(*builder, createComAudioOptions(objectData));
        } else {
            std::string guiClass = getGUIClassName(classname);
            Offset<Table> tableOffset = createReaderOptions(guiClass, objectData);
            if (tableOffset.o != 0) {
                options = CreateOptions(*builder, tableOffset);
            }
        }

        // children
        bool containChildrenElement = false;
        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            if (std::strcmp("Children", child->Name()) == 0) {
                containChildrenElement = true;
                break;
            }
            child = child->NextSiblingElement();
        }

        if (containChildrenElement) {
            child = child->FirstChildElement();
            while (child) {
                const tinyxml2::XMLAttribute* attribute = child->FirstAttribute();
                bool bHasType = false;
                while (attribute) {
                    std::string attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "ctype") {
                        children.push_back(createNodeTree(child, value));
                        bHasType = true;
                        break;
                    }
                    attribute = attribute->Next();
                }
                if (!bHasType) {
                    children.push_back(createNodeTree(child, "NodeObjectData"));
                }
                child = child->NextSiblingElement();
            }
        }

        std::string customClassName = "";
        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string attriname = attribute->Name();
            std::string value = attribute->Value();
            if (attriname == "CustomClassName") {
                customClassName = value;
                break;
            }
            attribute = attribute->Next();
        }

        return CreateNodeTree(*builder,
                              builder->CreateString(classname),
                              builder->CreateVector(children),
                              options,
                              builder->CreateString(customClassName));
    }

    Offset<Table> createReaderOptions(const std::string& guiClass,
                                      const tinyxml2::XMLElement* objectData) {
        if (guiClass == "Node")       return createNodeOptions(objectData);
        if (guiClass == "SingleNode") return createSingleNodeOptions(objectData);
        if (guiClass == "Sprite")     return createSpriteOptions(objectData);
        if (guiClass == "Particle")   return createParticleOptions(objectData);
        if (guiClass == "GameMap")    return createGameMapOptions(objectData);
        if (guiClass == "Button")     return createButtonOptions(objectData);
        if (guiClass == "CheckBox")   return createCheckBoxOptions(objectData);
        if (guiClass == "ImageView")  return createImageViewOptions(objectData);
        if (guiClass == "TextBMFont") return createTextBMFontOptions(objectData);
        if (guiClass == "Text")       return createTextOptions(objectData);
        if (guiClass == "TextField")  return createTextFieldOptions(objectData);
        if (guiClass == "TextAtlas")  return createTextAtlasOptions(objectData);
        if (guiClass == "LoadingBar") return createLoadingBarOptions(objectData);
        if (guiClass == "Slider")     return createSliderOptions(objectData);
        if (guiClass == "Layout")     return createLayoutOptions(objectData);
        if (guiClass == "ScrollView") return createScrollViewOptions(objectData);
        if (guiClass == "PageView")   return createPageViewOptions(objectData);
        if (guiClass == "ListView")   return createListViewOptions(objectData);
        if (guiClass == "Widget")     return createWidgetOptions(objectData);
        std::cerr << "[csd2csb] Warning: unsupported reader class: " << guiClass << std::endl;
        return Offset<Table>(0);
    }

    // ============================================================================
    // NodeReader & WidgetReader base options
    // ============================================================================
    Offset<Table> createNodeOptions(const tinyxml2::XMLElement* objectData) {
        return createBaseWidgetOptions(objectData, false);
    }

    Offset<Table> createWidgetOptions(const tinyxml2::XMLElement* objectData) {
        return createBaseWidgetOptions(objectData, true);
    }

    Offset<Table> createBaseWidgetOptions(const tinyxml2::XMLElement* objectData,
                                          bool isWidget) {
        std::string name = "";
        long actionTag = 0;
        Vec2 rotationSkew;
        int zOrder = 0;
        bool visible = true;
        uint8_t alpha = 255;
        int tag = 0;
        Vec2 position;
        Vec2 scale(1.0f, 1.0f);
        Vec2 anchorPoint;
        Color4B color(255, 255, 255, 255);
        Vec2 size;
        bool flipX = false;
        bool flipY = false;
        bool ignoreSize = false;
        bool touchEnabled = false;
        std::string frameEvent = "";
        std::string customProperty = "";
        std::string callbackType = "";
        std::string callbackName = "";

        bool positionXPercentEnabled = false;
        bool positionYPercentEnabled = false;
        float positionXPercent = 0;
        float positionYPercent = 0;
        bool sizeXPercentEnable = false;
        bool sizeYPercentEnable = false;
        float sizeXPercent = 0;
        float sizeYPercent = 0;
        bool stretchHorizontalEnabled = false;
        bool stretchVerticalEnabled = false;
        std::string horizontalEdge;
        std::string verticalEdge;
        float leftMargin = 0;
        float rightMargin = 0;
        float topMargin = 0;
        float bottomMargin = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string attriname = attribute->Name();
            std::string value = attribute->Value();

            if (attriname == "Name") {
                name = value;
            } else if (attriname == "ActionTag") {
                actionTag = std::atol(value.c_str());
            } else if (attriname == "RotationSkewX") {
                rotationSkew.x = std::atof(value.c_str());
            } else if (attriname == "RotationSkewY") {
                rotationSkew.y = std::atof(value.c_str());
            } else if (attriname == "Rotation") {
                // ignored in original
            } else if (attriname == "FlipX") {
                flipX = (value == "True");
            } else if (attriname == "FlipY") {
                flipY = (value == "True");
            } else if (attriname == "ZOrder") {
                zOrder = std::atoi(value.c_str());
            } else if (attriname == "Visible") {
                // ignored in original
            } else if (attriname == "VisibleForFrame") {
                visible = (value == "True");
            } else if (attriname == "Alpha") {
                alpha = static_cast<uint8_t>(std::atoi(value.c_str()));
            } else if (attriname == "Tag") {
                tag = std::atoi(value.c_str());
            } else if (attriname == "TouchEnable") {
                touchEnabled = (value == "True");
            } else if (attriname == "UserData") {
                customProperty = value;
            } else if (attriname == "FrameEvent") {
                frameEvent = value;
            } else if (isWidget && attriname == "CallBackType") {
                callbackType = value;
            } else if (isWidget && attriname == "CallBackName") {
                callbackName = value;
            } else if (attriname == P_Layout_PositionPercentXEnabled) {
                positionXPercentEnabled = (value == "True");
            } else if (attriname == P_Layout_PositionPercentYEnabled) {
                positionYPercentEnabled = (value == "True");
            } else if (attriname == P_Layout_PercentWidthEnable) {
                sizeXPercentEnable = (value == "True");
            } else if (attriname == P_Layout_PercentHeightEnable) {
                sizeYPercentEnable = (value == "True");
            } else if (attriname == P_Layout_StretchWidthEnable) {
                stretchHorizontalEnabled = (value == "True");
            } else if (attriname == P_Layout_StretchHeightEnable) {
                stretchVerticalEnabled = (value == "True");
            } else if (attriname == P_Layout_HorizontalEdge) {
                horizontalEdge = value;
            } else if (attriname == P_Layout_VerticalEdge) {
                verticalEdge = value;
            } else if (attriname == P_Layout_LeftMargin) {
                leftMargin = std::atof(value.c_str());
            } else if (attriname == P_Layout_RightMargin) {
                rightMargin = std::atof(value.c_str());
            } else if (attriname == P_Layout_TopMargin) {
                topMargin = std::atof(value.c_str());
            } else if (attriname == P_Layout_BottomMargin) {
                bottomMargin = std::atof(value.c_str());
            }

            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string attriname = child->Name();
            if (attriname == "Position") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "X") {
                        position.x = std::atof(value.c_str());
                    } else if (attriname == "Y") {
                        position.y = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (attriname == "Scale") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "ScaleX") {
                        scale.x = std::atof(value.c_str());
                    } else if (attriname == "ScaleY") {
                        scale.y = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (attriname == "AnchorPoint") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "ScaleX") {
                        anchorPoint.x = std::atof(value.c_str());
                    } else if (attriname == "ScaleY") {
                        anchorPoint.y = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (attriname == "CColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "A") {
                        color.a = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (attriname == "R") {
                        color.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (attriname == "G") {
                        color.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (attriname == "B") {
                        color.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    }
                    attribute = attribute->Next();
                }
            } else if (attriname == "Size") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "X") {
                        size.x = std::atof(value.c_str());
                    } else if (attriname == "Y") {
                        size.y = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (attriname == "PrePosition") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "X") {
                        positionXPercent = std::atof(value.c_str());
                    } else if (attriname == "Y") {
                        positionYPercent = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (attriname == "PreSize") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "X") {
                        sizeXPercent = std::atof(value.c_str());
                    } else if (attriname == "Y") {
                        sizeYPercent = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        RotationSkew f_rotationskew(rotationSkew.x, rotationSkew.y);
        Position f_position(position.x, position.y);
        Scale f_scale(scale.x, scale.y);
        AnchorPoint f_anchortpoint(anchorPoint.x, anchorPoint.y);
        Color f_color(color.a, color.r, color.g, color.b);
        FlatSize f_size(size.x, size.y);
        auto f_layoutComponent = CreateLayoutComponentTable(*builder,
                                                            positionXPercentEnabled,
                                                            positionYPercentEnabled,
                                                            positionXPercent,
                                                            positionYPercent,
                                                            sizeXPercentEnable,
                                                            sizeYPercentEnable,
                                                            sizeXPercent,
                                                            sizeYPercent,
                                                            stretchHorizontalEnabled,
                                                            stretchVerticalEnabled,
                                                            builder->CreateString(horizontalEdge),
                                                            builder->CreateString(verticalEdge),
                                                            leftMargin,
                                                            rightMargin,
                                                            topMargin,
                                                            bottomMargin);

        Offset<String> cbTypeOffset = isWidget ? builder->CreateString(callbackType) : Offset<String>(0);
        Offset<String> cbNameOffset = isWidget ? builder->CreateString(callbackName) : Offset<String>(0);

        auto options = CreateWidgetOptions(*builder,
                                           builder->CreateString(name),
                                           static_cast<int32_t>(actionTag),
                                           &f_rotationskew,
                                           zOrder,
                                           visible,
                                           alpha,
                                           tag,
                                           &f_position,
                                           &f_scale,
                                           &f_anchortpoint,
                                           &f_color,
                                           &f_size,
                                           flipX,
                                           flipY,
                                           ignoreSize,
                                           touchEnabled,
                                           builder->CreateString(frameEvent),
                                           builder->CreateString(customProperty),
                                           cbTypeOffset,
                                           cbNameOffset,
                                           f_layoutComponent);

        return *(Offset<Table>*)(&options);
    }

    // ============================================================================
    // SingleNode / ProjectNode / ComAudio / Sprite / Particle / GameMap
    // ============================================================================
    Offset<Table> createSingleNodeOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createNodeOptions(objectData);
        auto nodeOptions = *(Offset<WidgetOptions>*)(&temp);
        auto options = CreateSingleNodeOptions(*builder, nodeOptions);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createProjectNodeOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createNodeOptions(objectData);
        auto nodeOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string filename = "";
        float innerspeed = 1.0f;

        const tinyxml2::XMLAttribute* objattri = objectData->FirstAttribute();
        while (objattri) {
            std::string name = objattri->Name();
            if (name == "InnerActionSpeed") {
                innerspeed = std::atof(objattri->Value());
                break;
            }
            objattri = objattri->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "FileData") {
                const tinyxml2::XMLAttribute* attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        size_t pos = value.find_last_of('.');
                        std::string convert = value.substr(0, pos).append(".csb");
                        filename = convert;
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateProjectNodeOptions(*builder,
                                                nodeOptions,
                                                builder->CreateString(filename),
                                                innerspeed);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createComAudioOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createNodeOptions(objectData);
        auto nodeOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string name = "";
        bool enabled = false;
        bool loop = false;
        float volume = 0;

        std::string path = "";
        std::string plist = "";
        int resourceType = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string attriname = attribute->Name();
            std::string value = attribute->Value();
            if (attriname == "Loop") {
                loop = (value == "True");
            } else if (attriname == "Volume") {
                volume = std::atof(value.c_str());
            } else if (attriname == "Name") {
                name = value;
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string attriname = child->Name();
            if (attriname == "FileData") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    attriname = attribute->Name();
                    std::string value = attribute->Value();
                    if (attriname == "Path") {
                        path = value;
                    } else if (attriname == "Type") {
                        resourceType = 0;
                    } else if (attriname == "Plist") {
                        plist = value;
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateComAudioOptions(*builder,
                                             nodeOptions,
                                             builder->CreateString(name),
                                             enabled,
                                             loop,
                                             volume,
                                             CreateResourceData(*builder,
                                                                builder->CreateString(path),
                                                                builder->CreateString(plist),
                                                                resourceType));
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createSpriteOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createNodeOptions(objectData);
        auto nodeOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;
        int32_t blendSrc = CC_GL_ONE;
        int32_t blendDst = CC_GL_ONE_MINUS_SRC_ALPHA;

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "FileData") {
                std::string texture = "";
                const tinyxml2::XMLAttribute* attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        plistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (resourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "BlendFunc") {
                const tinyxml2::XMLAttribute* attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Src") {
                        blendSrc = std::atoi(value.c_str());
                    } else if (name == "Dst") {
                        blendDst = std::atoi(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        flatbuffers::BlendFunc f_blendFunc(blendSrc, blendDst);
        auto options = CreateSpriteOptions(*builder,
                                           nodeOptions,
                                           CreateResourceData(*builder,
                                                              builder->CreateString(path),
                                                              builder->CreateString(plistFile),
                                                              resourceType),
                                           &f_blendFunc);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createParticleOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createNodeOptions(objectData);
        auto nodeOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;
        int32_t blendSrc = CC_GL_ONE;
        int32_t blendDst = CC_GL_ONE_MINUS_SRC_ALPHA;

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "FileData") {
                const tinyxml2::XMLAttribute* attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = 0;
                    } else if (name == "Plist") {
                        plistFile = value;
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "BlendFunc") {
                const tinyxml2::XMLAttribute* attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Src") {
                        blendSrc = std::atoi(value.c_str());
                    } else if (name == "Dst") {
                        blendDst = std::atoi(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        flatbuffers::BlendFunc f_blendFunc(blendSrc, blendDst);
        auto options = CreateParticleSystemOptions(*builder,
                                                   nodeOptions,
                                                   CreateResourceData(*builder,
                                                                      builder->CreateString(path),
                                                                      builder->CreateString(plistFile),
                                                                      resourceType),
                                                   &f_blendFunc);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createGameMapOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createNodeOptions(objectData);
        auto nodeOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "FileData") {
                const tinyxml2::XMLAttribute* attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = 0;
                    } else if (name == "Plist") {
                        plistFile = value;
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateGameMapOptions(*builder,
                                            nodeOptions,
                                            CreateResourceData(*builder,
                                                               builder->CreateString(path),
                                                               builder->CreateString(plistFile),
                                                               resourceType));
        return *(Offset<Table>*)(&options);
    }

    // ============================================================================
    // UI Widget Readers
    // ============================================================================
    Offset<Table> createButtonOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        bool displaystate = true;
        bool scale9Enabled = false;
        Rect capInsets;
        std::string text = "";
        bool isLocalized = false;
        int fontSize = 14;
        std::string fontName = "";
        Color4B textColor(255, 255, 255, 255);
        Size scale9Size;

        std::string normalPath = "";
        std::string normalPlistFile = "";
        int normalResourceType = 0;

        std::string pressedPath = "";
        std::string pressedPlistFile = "";
        int pressedResourceType = 0;

        std::string disabledPath = "";
        std::string disabledPlistFile = "";
        int disabledResourceType = 0;

        std::string fontResourcePath = "";
        std::string fontResourcePlistFile = "";
        int fontResourceResourceType = 0;

        bool outlineEnabled = false;
        Color4B outlineColor = Color4B::BLACK();
        int outlineSize = 1;
        bool shadowEnabled = false;
        Color4B shadowColor = Color4B::BLACK();
        Size shadowOffset(2.0f, -2.0f);
        int shadowBlurRadius = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();

            if (name == "Scale9Enable") {
                if (value == "True") {
                    scale9Enabled = true;
                }
            } else if (name == "Scale9OriginX") {
                capInsets.origin.x = std::atof(value.c_str());
            } else if (name == "Scale9OriginY") {
                capInsets.origin.y = std::atof(value.c_str());
            } else if (name == "Scale9Width") {
                capInsets.size.width = std::atof(value.c_str());
            } else if (name == "Scale9Height") {
                capInsets.size.height = std::atof(value.c_str());
            } else if (name == "ButtonText") {
                text = value;
            } else if (name == "IsLocalized") {
                isLocalized = (value == "True");
            } else if (name == "FontSize") {
                fontSize = std::atoi(value.c_str());
            } else if (name == "FontName") {
                fontName = value;
            } else if (name == "DisplayState") {
                displaystate = (value == "True");
            } else if (name == "OutlineEnabled") {
                outlineEnabled = (value == "True");
            } else if (name == "OutlineSize") {
                outlineSize = std::atoi(value.c_str());
            } else if (name == "ShadowEnabled") {
                shadowEnabled = (value == "True");
            } else if (name == "ShadowOffsetX") {
                shadowOffset.width = std::atof(value.c_str());
            } else if (name == "ShadowOffsetY") {
                shadowOffset.height = std::atof(value.c_str());
            } else if (name == "ShadowBlurRadius") {
                shadowBlurRadius = std::atoi(value.c_str());
            }

            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();

            if (name == "Size" && scale9Enabled) {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "X") {
                        scale9Size.width = std::atof(value.c_str());
                    } else if (name == "Y") {
                        scale9Size.height = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "TextColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") {
                        textColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "G") {
                        textColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "B") {
                        textColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "DisabledFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        disabledPath = value;
                    } else if (name == "Type") {
                        disabledResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        disabledPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (disabledResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "PressedFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        pressedPath = value;
                    } else if (name == "Type") {
                        pressedResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        pressedPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (pressedResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "NormalFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        normalPath = value;
                    } else if (name == "Type") {
                        normalResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        normalPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (normalResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "FontResource") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        fontResourcePath = value;
                    } else if (name == "Type") {
                        fontResourceResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        fontResourcePlistFile = value;
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "OutlineColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "A") {
                        outlineColor.a = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "R") {
                        outlineColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "G") {
                        outlineColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "B") {
                        outlineColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "ShadowColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "A") {
                        shadowColor.a = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "R") {
                        shadowColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "G") {
                        shadowColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "B") {
                        shadowColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    }
                    attribute = attribute->Next();
                }
            }

            child = child->NextSiblingElement();
        }

        Color f_textColor(255, textColor.r, textColor.g, textColor.b);
        CapInsets f_capInsets(capInsets.origin.x, capInsets.origin.y, capInsets.size.width, capInsets.size.height);
        FlatSize f_scale9Size(scale9Size.width, scale9Size.height);
        flatbuffers::Color f_outlineColor(outlineColor.a, outlineColor.r, outlineColor.g, outlineColor.b);
        flatbuffers::Color f_shadowColor(shadowColor.a, shadowColor.r, shadowColor.g, shadowColor.b);

        auto options = CreateButtonOptions(*builder,
                                           widgetOptions,
                                           CreateResourceData(*builder,
                                                              builder->CreateString(normalPath),
                                                              builder->CreateString(normalPlistFile),
                                                              normalResourceType),
                                           CreateResourceData(*builder,
                                                              builder->CreateString(pressedPath),
                                                              builder->CreateString(pressedPlistFile),
                                                              pressedResourceType),
                                           CreateResourceData(*builder,
                                                              builder->CreateString(disabledPath),
                                                              builder->CreateString(disabledPlistFile),
                                                              disabledResourceType),
                                           CreateResourceData(*builder,
                                                              builder->CreateString(fontResourcePath),
                                                              builder->CreateString(fontResourcePlistFile),
                                                              fontResourceResourceType),
                                           builder->CreateString(text),
                                           builder->CreateString(fontName),
                                           fontSize,
                                           &f_textColor,
                                           &f_capInsets,
                                           &f_scale9Size,
                                           scale9Enabled,
                                           displaystate,
                                           outlineEnabled,
                                           &f_outlineColor,
                                           outlineSize,
                                           shadowEnabled,
                                           &f_shadowColor,
                                           shadowOffset.width,
                                           shadowOffset.height,
                                           shadowBlurRadius,
                                           isLocalized);

        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createCheckBoxOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        bool selectedState = false;
        bool displaystate = true;

        std::string backgroundboxPath = "";
        std::string backgroundboxPlistFile = "";
        int backgroundboxResourceType = 0;

        std::string backGroundBoxSelectedPath = "";
        std::string backGroundBoxSelectedPlistFile = "";
        int backGroundBoxSelectedResourceType = 0;

        std::string frontCrossPath = "";
        std::string frontCrossPlistFile = "";
        int frontCrossResourceType = 0;

        std::string backGroundBoxDisabledPath = "";
        std::string backGroundBoxDisabledPlistFile = "";
        int backGroundBoxDisabledResourceType = 0;

        std::string frontCrossDisabledPath = "";
        std::string frontCrossDisabledPlistFile = "";
        int frontCrossDisabledResourceType = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "CheckedState") {
                selectedState = (value == "True");
            } else if (name == "DisplayState") {
                displaystate = (value == "True");
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "NormalBackFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        backgroundboxPath = value;
                    } else if (name == "Type") {
                        backgroundboxResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        backgroundboxPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (backgroundboxResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "PressedBackFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        backGroundBoxSelectedPath = value;
                    } else if (name == "Type") {
                        backGroundBoxSelectedResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        backGroundBoxSelectedPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (backGroundBoxSelectedResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "NodeNormalFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        frontCrossPath = value;
                    } else if (name == "Type") {
                        frontCrossResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        frontCrossPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (frontCrossResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "DisableBackFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        backGroundBoxDisabledPath = value;
                    } else if (name == "Type") {
                        backGroundBoxDisabledResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        backGroundBoxDisabledPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (backGroundBoxDisabledResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "NodeDisableFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        frontCrossDisabledPath = value;
                    } else if (name == "Type") {
                        frontCrossDisabledResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        frontCrossDisabledPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (frontCrossDisabledResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateCheckBoxOptions(*builder,
                                             widgetOptions,
                                             CreateResourceData(*builder,
                                                                builder->CreateString(backgroundboxPath),
                                                                builder->CreateString(backgroundboxPlistFile),
                                                                backgroundboxResourceType),
                                             CreateResourceData(*builder,
                                                                builder->CreateString(backGroundBoxSelectedPath),
                                                                builder->CreateString(backGroundBoxSelectedPlistFile),
                                                                backGroundBoxSelectedResourceType),
                                             CreateResourceData(*builder,
                                                                builder->CreateString(frontCrossPath),
                                                                builder->CreateString(frontCrossPlistFile),
                                                                frontCrossResourceType),
                                             CreateResourceData(*builder,
                                                                builder->CreateString(backGroundBoxDisabledPath),
                                                                builder->CreateString(backGroundBoxDisabledPlistFile),
                                                                backGroundBoxDisabledResourceType),
                                             CreateResourceData(*builder,
                                                                builder->CreateString(frontCrossDisabledPath),
                                                                builder->CreateString(frontCrossDisabledPlistFile),
                                                                frontCrossDisabledResourceType),
                                             selectedState,
                                             displaystate);

        return *(Offset<Table>*)&options;
    }

    Offset<Table> createImageViewOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        bool scale9Enabled = false;
        Rect capInsets;
        Size scale9Size;

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "Scale9Enable") {
                if (value == "True") {
                    scale9Enabled = true;
                }
            } else if (name == "Scale9OriginX") {
                capInsets.origin.x = std::atof(value.c_str());
            } else if (name == "Scale9OriginY") {
                capInsets.origin.y = std::atof(value.c_str());
            } else if (name == "Scale9Width") {
                capInsets.size.width = std::atof(value.c_str());
            } else if (name == "Scale9Height") {
                capInsets.size.height = std::atof(value.c_str());
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "Size" && scale9Enabled) {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "X") {
                        scale9Size.width = std::atof(value.c_str());
                    } else if (name == "Y") {
                        scale9Size.height = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "FileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        plistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (resourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        CapInsets f_capInsets(capInsets.origin.x, capInsets.origin.y, capInsets.size.width, capInsets.size.height);
        FlatSize f_scale9Size(scale9Size.width, scale9Size.height);

        auto options = CreateImageViewOptions(*builder,
                                              widgetOptions,
                                              CreateResourceData(*builder,
                                                                 builder->CreateString(path),
                                                                 builder->CreateString(plistFile),
                                                                 resourceType),
                                              &f_capInsets,
                                              &f_scale9Size,
                                              scale9Enabled);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createTextBMFontOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string text = "Fnt Text Label";
        bool isLocalized = false;

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "LabelText") {
                text = value;
            } else if (name == "IsLocalized") {
                isLocalized = (value == "True");
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "LabelBMFontFile_CNB") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = 0;
                    } else if (name == "Plist") {
                        plistFile = value;
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateTextBMFontOptions(*builder,
                                               widgetOptions,
                                               CreateResourceData(*builder,
                                                                  builder->CreateString(path),
                                                                  builder->CreateString(plistFile),
                                                                  resourceType),
                                               builder->CreateString(text),
                                               isLocalized);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createTextOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        bool touchScaleEnabled = false;
        bool isCustomSize = false;
        std::string fontName = "";
        int fontSize = 20;
        std::string text = "Text Label";
        bool isLocalized = false;
        int areaWidth = 0;
        int areaHeight = 0;
        int h_alignment = 0;
        int v_alignment = 0;
        bool outlineEnabled = false;
        Color4B outlineColor = Color4B::BLACK();
        int outlineSize = 1;
        bool shadowEnabled = false;
        Color4B shadowColor = Color4B::BLACK();
        Size shadowOffset(2.0f, -2.0f);
        int shadowBlurRadius = 0;

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();

            if (name == "TouchScaleChangeAble") {
                touchScaleEnabled = (value == "True");
            } else if (name == "LabelText") {
                text = value;
            } else if (name == "IsLocalized") {
                isLocalized = (value == "True");
            } else if (name == "FontSize") {
                fontSize = std::atoi(value.c_str());
            } else if (name == "FontName") {
                fontName = value;
            } else if (name == "AreaWidth") {
                areaWidth = std::atoi(value.c_str());
            } else if (name == "AreaHeight") {
                areaHeight = std::atoi(value.c_str());
            } else if (name == "HorizontalAlignmentType") {
                if (value == "HT_Left") h_alignment = 0;
                else if (value == "HT_Center") h_alignment = 1;
                else if (value == "HT_Right") h_alignment = 2;
            } else if (name == "VerticalAlignmentType") {
                if (value == "VT_Top") v_alignment = 0;
                else if (value == "VT_Center") v_alignment = 1;
                else if (value == "VT_Bottom") v_alignment = 2;
            } else if (name == "IsCustomSize") {
                isCustomSize = (value == "True");
            } else if (name == "OutlineEnabled") {
                outlineEnabled = (value == "True");
            } else if (name == "OutlineSize") {
                outlineSize = std::atoi(value.c_str());
            } else if (name == "ShadowEnabled") {
                shadowEnabled = (value == "True");
            } else if (name == "ShadowOffsetX") {
                shadowOffset.width = std::atof(value.c_str());
            } else if (name == "ShadowOffsetY") {
                shadowOffset.height = std::atof(value.c_str());
            } else if (name == "ShadowBlurRadius") {
                shadowBlurRadius = std::atoi(value.c_str());
            }

            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "FontResource") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = 0;
                    } else if (name == "Plist") {
                        plistFile = value;
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "OutlineColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "A") {
                        outlineColor.a = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "R") {
                        outlineColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "G") {
                        outlineColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "B") {
                        outlineColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "ShadowColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "A") {
                        shadowColor.a = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "R") {
                        shadowColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "G") {
                        shadowColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    } else if (name == "B") {
                        shadowColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        flatbuffers::Color f_outlineColor(outlineColor.a, outlineColor.r, outlineColor.g, outlineColor.b);
        flatbuffers::Color f_shadowColor(shadowColor.a, shadowColor.r, shadowColor.g, shadowColor.b);

        auto options = CreateTextOptions(*builder,
                                         widgetOptions,
                                         CreateResourceData(*builder,
                                                            builder->CreateString(path),
                                                            builder->CreateString(plistFile),
                                                            resourceType),
                                         builder->CreateString(fontName),
                                         fontSize,
                                         builder->CreateString(text),
                                         areaWidth,
                                         areaHeight,
                                         h_alignment,
                                         v_alignment,
                                         touchScaleEnabled,
                                         isCustomSize,
                                         outlineEnabled,
                                         &f_outlineColor,
                                         outlineSize,
                                         shadowEnabled,
                                         &f_shadowColor,
                                         shadowOffset.width,
                                         shadowOffset.height,
                                         shadowBlurRadius,
                                         isLocalized);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createTextFieldOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        std::string fontName = "";
        int fontSize = 20;
        std::string text = "";
        bool isLocalized = false;
        std::string placeHolder = "Text Field";
        bool passwordEnabled = false;
        std::string passwordStyleText = "*";
        bool maxLengthEnabled = false;
        int maxLength = 10;
        int areaWidth = 0;
        int areaHeight = 0;
        bool isCustomSize = false;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();

            if (name == "PlaceHolderText") {
                placeHolder = value;
            } else if (name == "LabelText") {
                text = value;
            } else if (name == "IsLocalized") {
                isLocalized = (value == "True");
            } else if (name == "FontSize") {
                fontSize = std::atoi(value.c_str());
            } else if (name == "FontName") {
                fontName = value;
            } else if (name == "MaxLengthEnable") {
                maxLengthEnabled = (value == "True");
            } else if (name == "MaxLengthText") {
                maxLength = std::atoi(value.c_str());
            } else if (name == "PasswordEnable") {
                passwordEnabled = (value == "True");
            } else if (name == "PasswordStyleText") {
                passwordStyleText = value;
            } else if (name == "IsCustomSize") {
                isCustomSize = (value == "True");
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "FontResource") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = 0;
                    } else if (name == "Plist") {
                        plistFile = value;
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateTextFieldOptions(*builder,
                                              widgetOptions,
                                              CreateResourceData(*builder,
                                                                 builder->CreateString(path),
                                                                 builder->CreateString(plistFile),
                                                                 resourceType),
                                              builder->CreateString(fontName),
                                              fontSize,
                                              builder->CreateString(text),
                                              builder->CreateString(placeHolder),
                                              passwordEnabled,
                                              builder->CreateString(passwordStyleText),
                                              maxLengthEnabled,
                                              maxLength,
                                              areaWidth,
                                              areaHeight,
                                              isCustomSize,
                                              isLocalized);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createTextAtlasOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        std::string stringValue = "0123456789";
        int itemWidth = 0;
        int itemHeight = 0;
        std::string startCharMap = "";

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "LabelText") {
                stringValue = value;
            } else if (name == "CharWidth") {
                itemWidth = std::atoi(value.c_str());
            } else if (name == "CharHeight") {
                itemHeight = std::atoi(value.c_str());
            } else if (name == "StartChar") {
                startCharMap = value;
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "LabelAtlasFileImage_CNB") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = 0;
                    } else if (name == "Plist") {
                        plistFile = value;
                    }
                    attribute = attribute->Next();
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateTextAtlasOptions(*builder,
                                              widgetOptions,
                                              CreateResourceData(*builder,
                                                                 builder->CreateString(path),
                                                                 builder->CreateString(plistFile),
                                                                 resourceType),
                                              builder->CreateString(stringValue),
                                              builder->CreateString(startCharMap),
                                              itemWidth,
                                              itemHeight);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createLoadingBarOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        int percent = 80;
        int direction = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "ProgressType") {
                direction = (value == "Left_To_Right") ? 0 : 1;
            } else if (name == "ProgressInfo") {
                percent = std::atoi(value.c_str());
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "ImageFileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        plistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (resourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateLoadingBarOptions(*builder,
                                               widgetOptions,
                                               CreateResourceData(*builder,
                                                                  builder->CreateString(path),
                                                                  builder->CreateString(plistFile),
                                                                  resourceType),
                                               percent,
                                               direction);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createSliderOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string barFileNamePath = "";
        std::string barFileNamePlistFile = "";
        int barFileNameResourceType = 0;

        std::string ballNormalPath = "";
        std::string ballNormalPlistFile = "";
        int ballNormalResourceType = 0;

        std::string ballPressedPath = "";
        std::string ballPressedPlistFile = "";
        int ballPressedResourceType = 0;

        std::string ballDisabledPath = "";
        std::string ballDisabledPlistFile = "";
        int ballDisabledResourceType = 0;

        std::string progressBarPath = "";
        std::string progressBarPlistFile = "";
        int progressBarResourceType = 0;

        int percent = 0;
        bool displaystate = true;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "PercentInfo") {
                percent = std::atoi(value.c_str());
            } else if (name == "DisplayState") {
                displaystate = (value == "True");
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "BackGroundData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        barFileNamePath = value;
                    } else if (name == "Type") {
                        barFileNameResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        barFileNamePlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (barFileNameResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "BallNormalData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        ballNormalPath = value;
                    } else if (name == "Type") {
                        ballNormalResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        ballNormalPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (ballNormalResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "BallPressedData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        ballPressedPath = value;
                    } else if (name == "Type") {
                        ballPressedResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        ballPressedPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (ballPressedResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "BallDisabledData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        ballDisabledPath = value;
                    } else if (name == "Type") {
                        ballDisabledResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        ballDisabledPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (ballDisabledResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            } else if (name == "ProgressBarData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        progressBarPath = value;
                    } else if (name == "Type") {
                        progressBarResourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        progressBarPlistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (progressBarResourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        auto options = CreateSliderOptions(*builder,
                                           widgetOptions,
                                           CreateResourceData(*builder,
                                                              builder->CreateString(barFileNamePath),
                                                              builder->CreateString(barFileNamePlistFile),
                                                              barFileNameResourceType),
                                           CreateResourceData(*builder,
                                                              builder->CreateString(ballNormalPath),
                                                              builder->CreateString(ballNormalPlistFile),
                                                              ballNormalResourceType),
                                           CreateResourceData(*builder,
                                                              builder->CreateString(ballPressedPath),
                                                              builder->CreateString(ballPressedPlistFile),
                                                              ballPressedResourceType),
                                           CreateResourceData(*builder,
                                                              builder->CreateString(ballDisabledPath),
                                                              builder->CreateString(ballDisabledPlistFile),
                                                              ballDisabledResourceType),
                                           CreateResourceData(*builder,
                                                              builder->CreateString(progressBarPath),
                                                              builder->CreateString(progressBarPlistFile),
                                                              progressBarResourceType),
                                           percent,
                                           displaystate);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createLayoutOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        bool clipEnabled = false;
        Color3B bgColor;
        Color3B bgStartColor;
        Color3B bgEndColor;
        int colorType = 0;
        uint8_t bgColorOpacity = 255;
        Vec2 colorVector(0.0f, -0.5f);
        Rect capInsets;
        Size scale9Size;
        bool backGroundScale9Enabled = false;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();

            if (name == "ClipAble") {
                clipEnabled = (value == "True");
            } else if (name == "ComboBoxIndex") {
                colorType = std::atoi(value.c_str());
            } else if (name == "BackColorAlpha") {
                bgColorOpacity = static_cast<uint8_t>(std::atoi(value.c_str()));
            } else if (name == "Scale9Enable") {
                if (value == "True") {
                    backGroundScale9Enabled = true;
                }
            } else if (name == "Scale9OriginX") {
                capInsets.origin.x = std::atof(value.c_str());
            } else if (name == "Scale9OriginY") {
                capInsets.origin.y = std::atof(value.c_str());
            } else if (name == "Scale9Width") {
                capInsets.size.width = std::atof(value.c_str());
            } else if (name == "Scale9Height") {
                capInsets.size.height = std::atof(value.c_str());
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "Size" && backGroundScale9Enabled) {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "X") {
                        scale9Size.width = std::atof(value.c_str());
                    } else if (name == "Y") {
                        scale9Size.height = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
            } else if (name == "SingleColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "EndColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgEndColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgEndColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgEndColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "FirstColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgStartColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgStartColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgStartColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "ColorVector") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "ScaleX") colorVector.x = std::atof(value.c_str());
                    else if (name == "ScaleY") colorVector.y = std::atof(value.c_str());
                    attribute = attribute->Next();
                }
            } else if (name == "FileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        plistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (resourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        Color f_bgColor(255, bgColor.r, bgColor.g, bgColor.b);
        Color f_bgStartColor(255, bgStartColor.r, bgStartColor.g, bgStartColor.b);
        Color f_bgEndColor(255, bgEndColor.r, bgEndColor.g, bgEndColor.b);
        ColorVector f_colorVector(colorVector.x, colorVector.y);
        CapInsets f_capInsets(capInsets.origin.x, capInsets.origin.y, capInsets.size.width, capInsets.size.height);
        FlatSize f_scale9Size(scale9Size.width, scale9Size.height);

        auto options = CreatePanelOptions(*builder,
                                          widgetOptions,
                                          CreateResourceData(*builder,
                                                             builder->CreateString(path),
                                                             builder->CreateString(plistFile),
                                                             resourceType),
                                          clipEnabled,
                                          &f_bgColor,
                                          &f_bgStartColor,
                                          &f_bgEndColor,
                                          colorType,
                                          bgColorOpacity,
                                          &f_colorVector,
                                          &f_capInsets,
                                          &f_scale9Size,
                                          backGroundScale9Enabled);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createScrollViewOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        bool clipEnabled = false;
        Color3B bgColor;
        Color3B bgStartColor;
        Color3B bgEndColor;
        int colorType = 0;
        uint8_t bgColorOpacity = 255;
        Vec2 colorVector(0.0f, -0.5f);
        Rect capInsets;
        Size scale9Size;
        bool backGroundScale9Enabled = false;
        Size innerSize(200.0f, 300.0f);
        int direction = 0;
        bool bounceEnabled = false;
        bool scrollbarEnabled = true;
        bool scrollbarAutoHide = true;
        float scrollbarAutoHideTime = 0.2f;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();

            if (name == "ClipAble") {
                clipEnabled = strToBool(value);
            } else if (name == "ComboBoxIndex") {
                colorType = std::atoi(value.c_str());
            } else if (name == "BackColorAlpha") {
                bgColorOpacity = static_cast<uint8_t>(std::atoi(value.c_str()));
            } else if (name == "Scale9Enable") {
                backGroundScale9Enabled = strToBool(value);
            } else if (name == "Scale9OriginX") {
                capInsets.origin.x = std::atof(value.c_str());
            } else if (name == "Scale9OriginY") {
                capInsets.origin.y = std::atof(value.c_str());
            } else if (name == "Scale9Width") {
                capInsets.size.width = std::atof(value.c_str());
            } else if (name == "Scale9Height") {
                capInsets.size.height = std::atof(value.c_str());
            } else if (name == "ScrollDirectionType") {
                if (value == "Vertical") direction = 1;
                else if (value == "Horizontal") direction = 2;
                else if (value == "Vertical_Horizontal") direction = 3;
            } else if (name == "IsBounceEnabled") {
                bounceEnabled = strToBool(value);
            } else if (name == "BarEnabled") {
                scrollbarEnabled = strToBool(value);
            } else if (name == "BarAutoHide") {
                scrollbarAutoHide = strToBool(value);
            } else if (name == "BarAutoHideTime") {
                scrollbarAutoHideTime = std::atof(value.c_str());
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "InnerNodeSize") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Width") innerSize.width = std::atof(value.c_str());
                    else if (name == "Height") innerSize.height = std::atof(value.c_str());
                    attribute = attribute->Next();
                }
            } else if (name == "Size" && backGroundScale9Enabled) {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "X") scale9Size.width = std::atof(value.c_str());
                    else if (name == "Y") scale9Size.height = std::atof(value.c_str());
                    attribute = attribute->Next();
                }
            } else if (name == "SingleColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "EndColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgEndColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgEndColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgEndColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "FirstColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgStartColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgStartColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgStartColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "ColorVector") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "ScaleX") colorVector.x = std::atof(value.c_str());
                    else if (name == "ScaleY") colorVector.y = std::atof(value.c_str());
                    attribute = attribute->Next();
                }
            } else if (name == "FileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        plistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (resourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        Color f_bgColor(255, bgColor.r, bgColor.g, bgColor.b);
        Color f_bgStartColor(255, bgStartColor.r, bgStartColor.g, bgStartColor.b);
        Color f_bgEndColor(255, bgEndColor.r, bgEndColor.g, bgEndColor.b);
        ColorVector f_colorVector(colorVector.x, colorVector.y);
        CapInsets f_capInsets(capInsets.origin.x, capInsets.origin.y, capInsets.size.width, capInsets.size.height);
        FlatSize f_scale9Size(scale9Size.width, scale9Size.height);
        FlatSize f_innerSize(innerSize.width, innerSize.height);

        auto options = CreateScrollViewOptions(*builder,
                                               widgetOptions,
                                               CreateResourceData(*builder,
                                                                  builder->CreateString(path),
                                                                  builder->CreateString(plistFile),
                                                                  resourceType),
                                               clipEnabled,
                                               &f_bgColor,
                                               &f_bgStartColor,
                                               &f_bgEndColor,
                                               colorType,
                                               bgColorOpacity,
                                               &f_colorVector,
                                               &f_capInsets,
                                               &f_scale9Size,
                                               backGroundScale9Enabled,
                                               &f_innerSize,
                                               direction,
                                               bounceEnabled,
                                               scrollbarEnabled,
                                               scrollbarAutoHide,
                                               scrollbarAutoHideTime);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createPageViewOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        bool clipEnabled = false;
        Color3B bgColor;
        Color3B bgStartColor;
        Color3B bgEndColor;
        int colorType = 0;
        uint8_t bgColorOpacity = 255;
        Vec2 colorVector(0.0f, -0.5f);
        Rect capInsets;
        Size scale9Size;
        bool backGroundScale9Enabled = false;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();

            if (name == "ClipAble") {
                clipEnabled = (value == "True");
            } else if (name == "ComboBoxIndex") {
                colorType = std::atoi(value.c_str());
            } else if (name == "BackColorAlpha") {
                bgColorOpacity = static_cast<uint8_t>(std::atoi(value.c_str()));
            } else if (name == "Scale9Enable") {
                if (value == "True") {
                    backGroundScale9Enabled = true;
                }
            } else if (name == "Scale9OriginX") {
                capInsets.origin.x = std::atof(value.c_str());
            } else if (name == "Scale9OriginY") {
                capInsets.origin.y = std::atof(value.c_str());
            } else if (name == "Scale9Width") {
                capInsets.size.width = std::atof(value.c_str());
            } else if (name == "Scale9Height") {
                capInsets.size.height = std::atof(value.c_str());
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "Size" && backGroundScale9Enabled) {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "X") scale9Size.width = std::atof(value.c_str());
                    else if (name == "Y") scale9Size.height = std::atof(value.c_str());
                    attribute = attribute->Next();
                }
            } else if (name == "SingleColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "EndColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgEndColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgEndColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgEndColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "FirstColor") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "R") bgStartColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgStartColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgStartColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attribute = attribute->Next();
                }
            } else if (name == "ColorVector") {
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "ScaleX") colorVector.x = std::atof(value.c_str());
                    else if (name == "ScaleY") colorVector.y = std::atof(value.c_str());
                    attribute = attribute->Next();
                }
            } else if (name == "FileData") {
                std::string texture = "";
                attribute = child->FirstAttribute();
                while (attribute) {
                    name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        plistFile = value;
                        texture = value;
                    }
                    attribute = attribute->Next();
                }
                if (resourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        Color f_bgColor(255, bgColor.r, bgColor.g, bgColor.b);
        Color f_bgStartColor(255, bgStartColor.r, bgStartColor.g, bgStartColor.b);
        Color f_bgEndColor(255, bgEndColor.r, bgEndColor.g, bgEndColor.b);
        ColorVector f_colorVector(colorVector.x, colorVector.y);
        CapInsets f_capInsets(capInsets.origin.x, capInsets.origin.y, capInsets.size.width, capInsets.size.height);
        FlatSize f_scale9Size(scale9Size.width, scale9Size.height);

        auto options = CreatePageViewOptions(*builder,
                                             widgetOptions,
                                             CreateResourceData(*builder,
                                                                builder->CreateString(path),
                                                                builder->CreateString(plistFile),
                                                                resourceType),
                                             clipEnabled,
                                             &f_bgColor,
                                             &f_bgStartColor,
                                             &f_bgEndColor,
                                             colorType,
                                             bgColorOpacity,
                                             &f_colorVector,
                                             &f_capInsets,
                                             &f_scale9Size,
                                             backGroundScale9Enabled);
        return *(Offset<Table>*)(&options);
    }

    Offset<Table> createListViewOptions(const tinyxml2::XMLElement* objectData) {
        auto temp = createWidgetOptions(objectData);
        auto widgetOptions = *(Offset<WidgetOptions>*)(&temp);

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;

        bool clipEnabled = false;
        Color3B bgColor;
        Color3B bgStartColor;
        Color3B bgEndColor;
        int colorType = 0;
        uint8_t bgColorOpacity = 255;
        Vec2 colorVector(0.0f, -0.5f);
        Rect capInsets;
        Size scale9Size;
        bool backGroundScale9Enabled = false;
        Size innerSize(200.0f, 300.0f);
        int direction = 0;
        bool bounceEnabled = false;
        int itemMargin = 0;
        std::string directionType = "";
        std::string horizontalType = "";
        std::string verticalType = "";

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();

            if (name == "ClipAble") {
                clipEnabled = (value == "True");
            } else if (name == "ComboBoxIndex") {
                colorType = std::atoi(value.c_str());
            } else if (name == "BackColorAlpha") {
                bgColorOpacity = static_cast<uint8_t>(std::atoi(value.c_str()));
            } else if (name == "Scale9Enable") {
                if (value == "True") {
                    backGroundScale9Enabled = true;
                }
            } else if (name == "Scale9OriginX") {
                capInsets.origin.x = std::atof(value.c_str());
            } else if (name == "Scale9OriginY") {
                capInsets.origin.y = std::atof(value.c_str());
            } else if (name == "Scale9Width") {
                capInsets.size.width = std::atof(value.c_str());
            } else if (name == "Scale9Height") {
                capInsets.size.height = std::atof(value.c_str());
            } else if (name == "DirectionType") {
                directionType = value;
            } else if (name == "HorizontalType") {
                horizontalType = value;
            } else if (name == "VerticalType") {
                verticalType = value;
            } else if (name == "IsBounceEnabled") {
                bounceEnabled = (value == "True");
            } else if (name == "ItemMargin") {
                itemMargin = std::atoi(value.c_str());
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            std::string name = child->Name();
            if (name == "InnerNodeSize") {
                auto attributeInnerNodeSize = child->FirstAttribute();
                while (attributeInnerNodeSize) {
                    name = attributeInnerNodeSize->Name();
                    std::string value = attributeInnerNodeSize->Value();
                    if (name == "Width") innerSize.width = std::atof(value.c_str());
                    else if (name == "Height") innerSize.height = std::atof(value.c_str());
                    attributeInnerNodeSize = attributeInnerNodeSize->Next();
                }
            } else if (name == "Size" && backGroundScale9Enabled) {
                auto attributeSize = child->FirstAttribute();
                while (attributeSize) {
                    name = attributeSize->Name();
                    std::string value = attributeSize->Value();
                    if (name == "X") scale9Size.width = std::atof(value.c_str());
                    else if (name == "Y") scale9Size.height = std::atof(value.c_str());
                    attributeSize = attributeSize->Next();
                }
            } else if (name == "SingleColor") {
                auto attributeSingleColor = child->FirstAttribute();
                while (attributeSingleColor) {
                    name = attributeSingleColor->Name();
                    std::string value = attributeSingleColor->Value();
                    if (name == "R") bgColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attributeSingleColor = attributeSingleColor->Next();
                }
            } else if (name == "EndColor") {
                auto attributeEndColor = child->FirstAttribute();
                while (attributeEndColor) {
                    name = attributeEndColor->Name();
                    std::string value = attributeEndColor->Value();
                    if (name == "R") bgEndColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgEndColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgEndColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attributeEndColor = attributeEndColor->Next();
                }
            } else if (name == "FirstColor") {
                auto attributeFirstColor = child->FirstAttribute();
                while (attributeFirstColor) {
                    name = attributeFirstColor->Name();
                    std::string value = attributeFirstColor->Value();
                    if (name == "R") bgStartColor.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "G") bgStartColor.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                    else if (name == "B") bgStartColor.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                    attributeFirstColor = attributeFirstColor->Next();
                }
            } else if (name == "ColorVector") {
                auto attributeColorVector = child->FirstAttribute();
                while (attributeColorVector) {
                    name = attributeColorVector->Name();
                    std::string value = attributeColorVector->Value();
                    if (name == "ScaleX") colorVector.x = std::atof(value.c_str());
                    else if (name == "ScaleY") colorVector.y = std::atof(value.c_str());
                    attributeColorVector = attributeColorVector->Next();
                }
            } else if (name == "FileData") {
                std::string texture = "";
                auto attributeFileData = child->FirstAttribute();
                while (attributeFileData) {
                    name = attributeFileData->Name();
                    std::string value = attributeFileData->Value();
                    if (name == "Path") {
                        path = value;
                    } else if (name == "Type") {
                        resourceType = getResourceType(value);
                    } else if (name == "Plist") {
                        plistFile = value;
                        texture = value;
                    }
                    attributeFileData = attributeFileData->Next();
                }
                if (resourceType == 1) {
                    textures.push_back(builder->CreateString(texture));
                }
            }
            child = child->NextSiblingElement();
        }

        Color f_bgColor(255, bgColor.r, bgColor.g, bgColor.b);
        Color f_bgStartColor(255, bgStartColor.r, bgStartColor.g, bgStartColor.b);
        Color f_bgEndColor(255, bgEndColor.r, bgEndColor.g, bgEndColor.b);
        ColorVector f_colorVector(colorVector.x, colorVector.y);
        CapInsets f_capInsets(capInsets.origin.x, capInsets.origin.y, capInsets.size.width, capInsets.size.height);
        FlatSize f_scale9Size(scale9Size.width, scale9Size.height);
        FlatSize f_innerSize(innerSize.width, innerSize.height);

        auto options = CreateListViewOptions(*builder,
                                             widgetOptions,
                                             CreateResourceData(*builder,
                                                                builder->CreateString(path),
                                                                builder->CreateString(plistFile),
                                                                resourceType),
                                             clipEnabled,
                                             &f_bgColor,
                                             &f_bgStartColor,
                                             &f_bgEndColor,
                                             colorType,
                                             bgColorOpacity,
                                             &f_colorVector,
                                             &f_capInsets,
                                             &f_scale9Size,
                                             backGroundScale9Enabled,
                                             &f_innerSize,
                                             direction,
                                             bounceEnabled,
                                             itemMargin,
                                             builder->CreateString(directionType),
                                             builder->CreateString(horizontalType),
                                             builder->CreateString(verticalType));
        return *(Offset<Table>*)(&options);
    }

    // ============================================================================
    // NodeAction / Timeline / Frame serialization
    // ============================================================================
    Offset<NodeAction> createNodeAction(const tinyxml2::XMLElement* objectData) {
        int duration = 0;
        float speed = 0.0f;
        std::string currentAnimationName = "";

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "Duration") {
                duration = std::atoi(value.c_str());
            } else if (name == "Speed") {
                speed = std::atof(value.c_str());
            } else if (name == "ActivedAnimationName") {
                currentAnimationName = value;
            }
            attribute = attribute->Next();
        }

        std::vector<Offset<TimeLine>> timelines;
        const tinyxml2::XMLElement* timelineElement = objectData->FirstChildElement();
        while (timelineElement) {
            timelines.push_back(createTimeLine(timelineElement));
            timelineElement = timelineElement->NextSiblingElement();
        }

        return CreateNodeAction(*builder,
                                duration,
                                speed,
                                builder->CreateVector(timelines),
                                builder->CreateString(currentAnimationName));
    }

    Offset<AnimationInfo> createAnimationInfo(const tinyxml2::XMLElement* objectData) {
        std::string infoName = "";
        int startIndex = 0;
        int endIndex = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string attriname = attribute->Name();
            std::string attrivalue = attribute->Value();
            if (attriname == "Name") {
                infoName = attrivalue;
            } else if (attriname == "StartIndex") {
                startIndex = std::atoi(attrivalue.c_str());
            } else if (attriname == "EndIndex") {
                endIndex = std::atoi(attrivalue.c_str());
            }
            attribute = attribute->Next();
        }
        return CreateAnimationInfo(*builder, builder->CreateString(infoName), startIndex, endIndex);
    }

    Offset<TimeLine> createTimeLine(const tinyxml2::XMLElement* objectData) {
        int actionTag = 0;
        std::string property = "";

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "ActionTag") {
                actionTag = std::atoi(value.c_str());
            } else if (name == "Property") {
                property = value;
            }
            attribute = attribute->Next();
        }

        std::vector<Offset<Frame>> frames;
        const tinyxml2::XMLElement* frameElement = objectData->FirstChildElement();
        while (frameElement) {
            Offset<Frame> frame;

            if (property == Property_VisibleForFrame) {
                auto boolFrame = createBoolFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, 0, 0, 0, 0, boolFrame);
            } else if (property == Property_Position) {
                auto pointFrame = createPointFrame(frameElement);
                frame = CreateFrame(*builder, pointFrame);
            } else if (property == Property_Scale) {
                auto scaleFrame = createScaleFrame(frameElement);
                frame = CreateFrame(*builder, 0, scaleFrame);
            } else if (property == Property_RotationSkew) {
                auto scaleFrame = createScaleFrame(frameElement);
                frame = CreateFrame(*builder, 0, scaleFrame);
            } else if (property == Property_CColor) {
                auto colorFrame = createColorFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, colorFrame);
            } else if (property == Property_FileData) {
                auto textureFrame = createTextureFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, 0, textureFrame);
            } else if (property == Property_FrameEvent) {
                auto eventFrame = createEventFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, 0, 0, eventFrame);
            } else if (property == Property_Alpha) {
                auto intFrame = createIntFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, 0, 0, 0, intFrame);
            } else if (property == Property_AnchorPoint) {
                auto scaleFrame = createScaleFrame(frameElement);
                frame = CreateFrame(*builder, 0, scaleFrame);
            } else if (property == Property_ZOrder) {
                auto intFrame = createIntFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, 0, 0, 0, intFrame);
            } else if (property == Property_ActionValue) {
                auto innerActionFrame = createInnerActionFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, 0, 0, 0, 0, 0, innerActionFrame);
            } else if (property == Property_BlendValue) {
                auto blendFrame = createBlendFrame(frameElement);
                frame = CreateFrame(*builder, 0, 0, 0, 0, 0, 0, 0, 0, blendFrame);
            }

            frames.push_back(frame);
            frameElement = frameElement->NextSiblingElement();
        }

        return CreateTimeLine(*builder,
                              builder->CreateString(property),
                              actionTag,
                              builder->CreateVector(frames));
    }

    Offset<PointFrame> createPointFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        Vec2 position;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "X") {
                position.x = std::atof(value.c_str());
            } else if (name == "Y") {
                position.y = std::atof(value.c_str());
            } else if (name == "FrameIndex") {
                frameIndex = std::atoi(value.c_str());
            } else if (name == "Tween") {
                tween = (value == "True");
            }
            attribute = attribute->Next();
        }

        Position f_position(position.x, position.y);
        return CreatePointFrame(*builder,
                                frameIndex,
                                tween,
                                &f_position,
                                createEasingData(objectData->FirstChildElement()));
    }

    Offset<ScaleFrame> createScaleFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        Vec2 scale;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "X") {
                scale.x = std::atof(value.c_str());
            } else if (name == "Y") {
                scale.y = std::atof(value.c_str());
            } else if (name == "FrameIndex") {
                frameIndex = std::atoi(value.c_str());
            } else if (name == "Tween") {
                tween = (value == "True");
            }
            attribute = attribute->Next();
        }

        Scale f_scale(scale.x, scale.y);
        return CreateScaleFrame(*builder,
                                frameIndex,
                                tween,
                                &f_scale,
                                createEasingData(objectData->FirstChildElement()));
    }

    Offset<ColorFrame> createColorFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        Color3B color;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "FrameIndex") {
                frameIndex = std::atoi(value.c_str());
            } else if (name == "Tween") {
                tween = (value == "True");
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            attribute = child->FirstAttribute();
            while (attribute) {
                std::string name = attribute->Name();
                std::string value = attribute->Value();
                if (name == "R") color.r = static_cast<uint8_t>(std::atoi(value.c_str()));
                else if (name == "G") color.g = static_cast<uint8_t>(std::atoi(value.c_str()));
                else if (name == "B") color.b = static_cast<uint8_t>(std::atoi(value.c_str()));
                attribute = attribute->Next();
            }
            child = child->NextSiblingElement();
        }

        Color f_color(255, color.r, color.g, color.b);
        return CreateColorFrame(*builder,
                                frameIndex,
                                tween,
                                &f_color,
                                createEasingData(objectData->FirstChildElement()));
    }

    Offset<TextureFrame> createTextureFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;

        std::string path = "";
        std::string plistFile = "";
        int resourceType = 0;
        std::string texture = "";

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string attriname = attribute->Name();
            std::string value = attribute->Value();
            if (attriname == "FrameIndex") {
                frameIndex = std::atoi(value.c_str());
            } else if (attriname == "Tween") {
                tween = (value == "True");
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* child = objectData->FirstChildElement();
        while (child) {
            attribute = child->FirstAttribute();
            while (attribute) {
                std::string attriname = attribute->Name();
                std::string value = attribute->Value();
                if (attriname == "Path") {
                    path = value;
                } else if (attriname == "Type") {
                    resourceType = getResourceType(value);
                } else if (attriname == "Plist") {
                    plistFile = value;
                    texture = value;
                }
                attribute = attribute->Next();
            }
            if (resourceType == 1) {
                textures.push_back(builder->CreateString(texture));
            }
            child = child->NextSiblingElement();
        }

        return CreateTextureFrame(*builder,
                                  frameIndex,
                                  tween,
                                  CreateResourceData(*builder,
                                                     builder->CreateString(path),
                                                     builder->CreateString(plistFile),
                                                     resourceType),
                                  createEasingData(objectData->FirstChildElement()));
    }

    Offset<EventFrame> createEventFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        std::string value = "";

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string attrivalue = attribute->Value();
            if (name == "Value") {
                value = attrivalue;
            } else if (name == "FrameIndex") {
                frameIndex = std::atoi(attrivalue.c_str());
            } else if (name == "Tween") {
                tween = (attrivalue == "True");
            }
            attribute = attribute->Next();
        }

        return CreateEventFrame(*builder,
                                frameIndex,
                                tween,
                                builder->CreateString(value),
                                createEasingData(objectData->FirstChildElement()));
    }

    Offset<IntFrame> createIntFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        int value = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string attrivalue = attribute->Value();
            if (name == "Value") {
                value = std::atoi(attrivalue.c_str());
            } else if (name == "FrameIndex") {
                frameIndex = std::atoi(attrivalue.c_str());
            } else if (name == "Tween") {
                tween = (attrivalue == "True");
            }
            attribute = attribute->Next();
        }

        return CreateIntFrame(*builder,
                              frameIndex,
                              tween,
                              value,
                              createEasingData(objectData->FirstChildElement()));
    }

    Offset<BoolFrame> createBoolFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        bool value = true;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string attrivalue = attribute->Value();
            if (name == "Value") {
                value = (attrivalue == "True");
            } else if (name == "FrameIndex") {
                frameIndex = std::atoi(attrivalue.c_str());
            } else if (name == "Tween") {
                tween = (attrivalue == "True");
            }
            attribute = attribute->Next();
        }

        return CreateBoolFrame(*builder,
                               frameIndex,
                               tween,
                               value,
                               createEasingData(objectData->FirstChildElement()));
    }

    Offset<InnerActionFrame> createInnerActionFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        int innerActionType = 0;
        std::string currentAniamtionName = "";
        int singleFrameIndex = 0;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string attrivalue = attribute->Value();
            if (name == "InnerActionType") {
                if (attrivalue == "LoopAction") innerActionType = 0;
                else if (attrivalue == "NoLoopAction") innerActionType = 1;
                else if (attrivalue == "SingleFrame") innerActionType = 2;
            } else if (name == "CurrentAniamtionName") {
                currentAniamtionName = attrivalue;
            } else if (name == "SingleFrameIndex") {
                singleFrameIndex = std::atoi(attrivalue.c_str());
            } else if (name == "FrameIndex") {
                frameIndex = std::atoi(attrivalue.c_str());
            } else if (name == "Tween") {
                tween = (attrivalue == "True");
            }
            attribute = attribute->Next();
        }

        return CreateInnerActionFrame(*builder,
                                      frameIndex,
                                      tween,
                                      innerActionType,
                                      builder->CreateString(currentAniamtionName),
                                      singleFrameIndex,
                                      createEasingData(objectData->FirstChildElement()));
    }

    Offset<BlendFrame> createBlendFrame(const tinyxml2::XMLElement* objectData) {
        int frameIndex = 0;
        bool tween = true;
        int32_t src = CC_GL_ONE, dst = CC_GL_ONE_MINUS_SRC_ALPHA;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "FrameIndex") {
                frameIndex = std::atoi(value.c_str());
            } else if (name == "Tween") {
                tween = (value == "True");
            } else if (name == "Src") {
                src = std::atoi(value.c_str());
            } else if (name == "Dst") {
                dst = std::atoi(value.c_str());
            }
            attribute = attribute->Next();
        }

        Offset<EasingData> easingData;
        flatbuffers::BlendFunc blendFunc(src, dst);
        return CreateBlendFrame(*builder,
                                frameIndex,
                                tween,
                                &blendFunc,
                                easingData);
    }

    Offset<EasingData> createEasingData(const tinyxml2::XMLElement* objectData) {
        if (!objectData) {
            return 0;
        }

        int type = -1;
        std::vector<flatbuffers::Position> points;

        const tinyxml2::XMLAttribute* attribute = objectData->FirstAttribute();
        while (attribute) {
            std::string name = attribute->Name();
            std::string value = attribute->Value();
            if (name == "Type") {
                type = std::atoi(value.c_str());
                break;
            }
            attribute = attribute->Next();
        }

        const tinyxml2::XMLElement* Points = objectData->FirstChildElement();
        if (Points) {
            const tinyxml2::XMLElement* PointF = Points->FirstChildElement();
            while (PointF) {
                Vec2 pointF;
                attribute = PointF->FirstAttribute();
                while (attribute) {
                    std::string name = attribute->Name();
                    std::string value = attribute->Value();
                    if (name == "X") {
                        pointF.x = std::atof(value.c_str());
                    } else if (name == "Y") {
                        pointF.y = std::atof(value.c_str());
                    }
                    attribute = attribute->Next();
                }
                flatbuffers::Position f_PointF(pointF.x, pointF.y);
                points.push_back(f_PointF);
                PointF = PointF->NextSiblingElement();
            }
        }

        return CreateEasingData(*builder,
                                type,
                                builder->CreateVectorOfStructs(points));
    }
};

struct LintIssue {
    std::string nodeName;
    std::string ctype;
    std::string rule;
    std::string message;
};

static void lintNodeRecursive(const tinyxml2::XMLElement* node, std::vector<LintIssue>& issues) {
    if (!node) return;

    const char* nameAttr = node->Attribute("Name");
    const char* ctypeAttr = node->Attribute("ctype");
    std::string nodeName = nameAttr ? nameAttr : "<unnamed>";
    std::string ctype = ctypeAttr ? ctypeAttr : "<unknown>";

    // Rule 1: RotationSkewX != RotationSkewY (triggers CCNode.cpp:311 assertion on native clone)
    const char* rotXStr = node->Attribute("RotationSkewX");
    const char* rotYStr = node->Attribute("RotationSkewY");
    if (rotXStr || rotYStr) {
        float rx = rotXStr ? static_cast<float>(std::atof(rotXStr)) : 0.0f;
        float ry = rotYStr ? static_cast<float>(std::atof(rotYStr)) : 0.0f;
        if (std::fabs(rx - ry) > 1e-4f) {
            issues.push_back({nodeName, ctype, "RotationSkewMismatch",
                              "RotationSkewX (" + std::string(rotXStr ? rotXStr : "0") +
                              ") != RotationSkewY (" + std::string(rotYStr ? rotYStr : "0") +
                              ") will trigger CCNode::getRotation() assertion on native"});
        }
    }

    // Rule 2: LoadingBarObjectData using non-standard BarEnabled instead of ProgressInfo
    if (ctype == "LoadingBarObjectData" && node->Attribute("BarEnabled")) {
        issues.push_back({nodeName, ctype, "LoadingBarInvalidAttr",
                          "Uses 'BarEnabled' which breaks Cocos Studio 3.10 XML serializer; use 'ProgressInfo' instead"});
    }

    // Rule 3: ScrollViewObjectData / ListViewObjectData InnerNodeSize Width/Height with decimal point
    if (ctype == "ScrollViewObjectData" || ctype == "ListViewObjectData") {
        const tinyxml2::XMLElement* inner = node->FirstChildElement("InnerNodeSize");
        if (inner) {
            const char* w = inner->Attribute("Width");
            const char* h = inner->Attribute("Height");
            if ((w && std::strchr(w, '.') != nullptr) || (h && std::strchr(h, '.') != nullptr)) {
                issues.push_back({nodeName, ctype, "InnerNodeSizeFloat",
                                  "InnerNodeSize Width/Height contains decimal point (" +
                                  std::string(w ? w : "") + ", " + std::string(h ? h : "") +
                                  "), which crashes Cocos Studio 3.10 C# Int32.Parse"});
            }
        }
    }

    // Rule 4: ProjectNodeObjectData with empty FileData Path
    if (ctype == "ProjectNodeObjectData") {
        const tinyxml2::XMLElement* fd = node->FirstChildElement("FileData");
        const char* p = fd ? fd->Attribute("Path") : nullptr;
        if (!p || p[0] == '\0') {
            issues.push_back({nodeName, ctype, "EmptyProjectNodePath",
                              "ProjectNodeObjectData has empty FileData Path (serializes to '.csb')"});
        }
    }

    const tinyxml2::XMLElement* children = node->FirstChildElement("Children");
    if (children) {
        const tinyxml2::XMLElement* child = children->FirstChildElement("AbstractNodeData");
        while (child) {
            lintNodeRecursive(child, issues);
            child = child->NextSiblingElement("AbstractNodeData");
        }
    }
}

static int runLintFile(const std::string& inputPath, std::vector<LintIssue>& issues) {
    tinyxml2::XMLDocument doc;
    if (doc.LoadFile(inputPath.c_str()) != tinyxml2::XML_SUCCESS) {
        std::cerr << "[csd2csb] Error: failed to parse XML file: " << inputPath << "\n";
        return 1;
    }
    const tinyxml2::XMLElement* root = doc.RootElement();
    if (!root) return 1;
    const tinyxml2::XMLElement* content1 = root->FirstChildElement("Content");
    const tinyxml2::XMLElement* content2 = content1 ? content1->FirstChildElement("Content") : nullptr;
    const tinyxml2::XMLElement* objData = content2 ? content2->FirstChildElement("ObjectData") : nullptr;
    if (objData) {
        lintNodeRecursive(objData, issues);
    }
    return 0;
}

} // namespace csd2csb

static void printUsage(const char* prog) {
    std::cerr << "Usage:\n"
              << "  " << prog << " <input.csd> <output.csb> [--simulator] [--check]\n"
              << "  " << prog << " --check <input.csd>\n";
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        printUsage(argv[0]);
        return 2;
    }

    if (std::strcmp(argv[1], "--check") == 0) {
        std::string inputPath = argv[2];
        std::vector<csd2csb::LintIssue> issues;
        if (csd2csb::runLintFile(inputPath, issues) != 0) {
            return 1;
        }
        for (const auto& issue : issues) {
            std::cerr << "[csd2csb][WARN][" << issue.rule << "] "
                      << issue.nodeName << " (" << issue.ctype << "): "
                      << issue.message << "\n";
        }
        return issues.empty() ? 0 : 3;
    }

    std::string inputPath = argv[1];
    std::string outputPath = argv[2];
    bool isSimulator = false;
    bool runCheck = false;

    for (int i = 3; i < argc; ++i) {
        if (std::strcmp(argv[i], "--simulator") == 0) {
            isSimulator = true;
        } else if (std::strcmp(argv[i], "--check") == 0) {
            runCheck = true;
        }
    }

    if (runCheck) {
        std::vector<csd2csb::LintIssue> issues;
        csd2csb::runLintFile(inputPath, issues);
        for (const auto& issue : issues) {
            std::cerr << "[csd2csb][WARN][" << issue.rule << "] "
                      << issue.nodeName << " (" << issue.ctype << "): "
                      << issue.message << "\n";
        }
    }

    csd2csb::Serializer serializer;
    serializer.isSimulator = isSimulator;
    std::string err = serializer.serializeWithXMLFile(inputPath, outputPath);
    if (!err.empty()) {
        std::cerr << "[csd2csb] Error: " << err << "\n";
        return 1;
    }

    // Verify generated FlatBuffers binary buffer immediately
    std::string buf;
    if (!flatbuffers::LoadFile(outputPath.c_str(), true, &buf)) {
        std::cerr << "[csd2csb] Error: failed to reload output file: " << outputPath << "\n";
        return 1;
    }
    flatbuffers::Verifier verifier(reinterpret_cast<const uint8_t*>(buf.data()), buf.size());
    if (!flatbuffers::VerifyCSParseBinaryBuffer(verifier)) {
        std::cerr << "[csd2csb] Error: generated CSB failed FlatBuffers verification: " << outputPath << "\n";
        return 1;
    }

    return 0;
}
