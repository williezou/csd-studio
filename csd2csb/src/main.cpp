#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "csd2csb/CsdLinter.h"
#include "csd2csb/CsdSerializer.h"

namespace {

void printUsage(const char* prog) {
    std::cerr << "Usage:\n"
              << "  " << prog << " <input.csd> <output.csb> [--simulator] [--check]\n"
              << "  " << prog << " --check <input.csd>\n";
}

void printIssues(const std::vector<csd2csb::LintIssue>& issues) {
    for (const auto& issue : issues) {
        std::cerr << "[csd2csb][WARN][" << issue.rule << "] "
                  << issue.nodeName << " (" << issue.ctype << "): "
                  << issue.message << "\n";
    }
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 3) {
        printUsage(argv[0]);
        return 2;
    }

    if (std::strcmp(argv[1], "--check") == 0) {
        csd2csb::CsdSerializer serializer;
        csd2csb::CsdLinter linter(serializer);
        std::vector<csd2csb::LintIssue> issues;
        if (linter.checkFile(argv[2], issues) != 0) {
            return 1;
        }
        printIssues(issues);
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

    csd2csb::CsdSerializer serializer(isSimulator);
    if (runCheck) {
        csd2csb::CsdLinter linter(serializer);
        std::vector<csd2csb::LintIssue> issues;
        if (linter.checkFile(inputPath, issues) != 0) {
            return 1;
        }
        printIssues(issues);
    }

    std::string err = serializer.serializeFile(inputPath, outputPath);
    if (!err.empty()) {
        std::cerr << "[csd2csb] Error: " << err << "\n";
        return 1;
    }

    return 0;
}
