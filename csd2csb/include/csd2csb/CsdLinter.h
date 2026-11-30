#pragma once

#include <memory>
#include <string>
#include <vector>
#include "tinyxml2.h"
#include "csd2csb/CsdSerializer.h"

namespace csd2csb {

struct LintIssue {
    std::string nodeName;
    std::string ctype;
    std::string rule;
    std::string message;
};

struct LintNodeContext {
    const tinyxml2::XMLElement* element = nullptr;
    std::string nodeName;
    std::string ctype;
    bool hasCtypeAttr = false;
    bool isRoot = false;
};

class ILintRule {
public:
    virtual ~ILintRule() = default;
    virtual void checkNode(const LintNodeContext& nodeCtx, std::vector<LintIssue>& issues) const = 0;
};

class CsdLinter {
public:
    explicit CsdLinter(const CsdSerializer& serializer);

    // Returns 0 if XML was parsed and traversed successfully (issues populated), or 1 on structural/IO error.
    int checkFile(const std::string& inputPath, std::vector<LintIssue>& issues) const;
    int checkXmlString(const std::string& xmlContent,
                       std::vector<LintIssue>& issues,
                       std::string* errorOut = nullptr) const;

private:
    void checkNodeRecursive(const tinyxml2::XMLElement* node,
                            std::vector<LintIssue>& issues,
                            bool isRoot) const;

    std::vector<std::unique_ptr<ILintRule>> rules_;
};

} // namespace csd2csb
