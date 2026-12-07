#pragma once
// Crash-safe replacement for small persistent records on LittleFS/PortduinoFS.
// The backup is deliberately retained until the staged file has been renamed
// into place. hzAtomicRecover() completes an interrupted replacement at boot.
#include <stdint.h>
#if defined(ARCH_PORTDUINO)
#include "PortduinoFS.h"
#else
#include "LittleFS.h"
#endif
#include <string>
#include <utility>

namespace hzfs {
inline std::string sidePath(const char *path, const char *suffix)
{
    return std::string(path ? path : "") + suffix;
}

inline bool recover(fs::FS &fs, const char *path)
{
    if (!path || !*path) return false;
    const std::string tmp = sidePath(path, ".tmp");
    const std::string bak = sidePath(path, ".bak");
    bool ok = true;
    if (!fs.exists(path) && fs.exists(bak.c_str()))
        ok = fs.rename(bak.c_str(), path);
    if (fs.exists(path) && fs.exists(bak.c_str()))
        fs.remove(bak.c_str());
    if (fs.exists(tmp.c_str()))
        fs.remove(tmp.c_str());
    return ok;
}

// Writer must write to the supplied File and return false on any short write.
// totalBytes is the expected final size; verification catches short writes,
// failed flushes and invalid staging files before the old file is touched.
template <typename Writer>
bool atomicReplace(fs::FS &fs, const char *path, size_t totalBytes, Writer writer)
{
    if (!path || !*path) return false;
    const std::string tmp = sidePath(path, ".tmp");
    const std::string bak = sidePath(path, ".bak");
    if (fs.exists(tmp.c_str())) fs.remove(tmp.c_str());

    File out = fs.open(tmp.c_str(), "w");
    if (!out) return false;
    bool written = writer(out);
    out.flush();
    out.close();
    if (!written) {
        fs.remove(tmp.c_str());
        return false;
    }

    File verify = fs.open(tmp.c_str(), "r");
    const bool valid = verify && verify.size() == totalBytes;
    verify.close();
    if (!valid) {
        fs.remove(tmp.c_str());
        return false;
    }

    if (fs.exists(bak.c_str())) fs.remove(bak.c_str());
    const bool hadOriginal = fs.exists(path);
    if (hadOriginal && !fs.rename(path, bak.c_str())) {
        fs.remove(tmp.c_str());
        return false;
    }
    if (!fs.rename(tmp.c_str(), path)) {
        if (hadOriginal && fs.exists(bak.c_str()))
            fs.rename(bak.c_str(), path);
        fs.remove(tmp.c_str());
        return false;
    }
    if (fs.exists(bak.c_str())) fs.remove(bak.c_str());
    return true;
}
} // namespace hzfs
