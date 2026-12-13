#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

static std::string resolvePath(const std::string& rel) {
    if (std::filesystem::exists(rel)) {
        return rel;
    }
    const std::string parentRel = "../" + rel;
    if (std::filesystem::exists(parentRel)) {
        return parentRel;
    }
    return rel;
}

int main() {
    const std::string headerPath = resolvePath("xv6_syscalls/b2_syscalls.h");
    const std::string kernelPath = resolvePath("xv6_syscalls/kernel_hooks.c");
    const std::string userProgPath = resolvePath("xv6_syscalls/elevtest.c");
    const std::string scriptPath = resolvePath("xv6_syscalls/apply_to_xv6.sh");

    assert(std::filesystem::exists(headerPath));
    assert(std::filesystem::exists(kernelPath));
    assert(std::filesystem::exists(userProgPath));
    assert(std::filesystem::exists(scriptPath));

    std::ifstream hFile(headerPath);
    std::string hContent((std::istreambuf_iterator<char>(hFile)),
                         std::istreambuf_iterator<char>());
    assert(hContent.find("SYS_setprocweight 22") != std::string::npos);
    assert(hContent.find("SYS_setmemlimit   23") != std::string::npos);
    assert(hContent.find("SYS_settrace      24") != std::string::npos);

    std::ifstream kFile(kernelPath);
    std::string kContent((std::istreambuf_iterator<char>(kFile)),
                         std::istreambuf_iterator<char>());
    assert(kContent.find("sys_setprocweight") != std::string::npos);
    assert(kContent.find("sys_setmemlimit") != std::string::npos);
    assert(kContent.find("sys_settrace") != std::string::npos);

    const std::string syntaxCmd =
        "cc -x c -fsyntax-only -Wall -Wextra -Duint64='unsigned long' "
        "-Dint='int' " + headerPath;
    const int rcHeader = std::system(syntaxCmd.c_str());
    assert(rcHeader == 0);

    std::cout << "[PASS] testPhase10Xv6SyscallArtifactsAndConstants\n";
    std::cout << "\nAll Phase 10 xv6 System Call verification checks passed!\n";
    return 0;
}
