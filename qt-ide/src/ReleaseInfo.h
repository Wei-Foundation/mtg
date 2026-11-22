#pragma once
// Single source of truth for the BlockFlow release identity.
// Shown in the About dialog, installer and README so "what is the official
// build" is unambiguous.

#include <QString>

namespace releaseInfo {
inline constexpr const char* product = "BlockFlow";
inline constexpr const char* version = "1.0.0";
inline constexpr const char* channel = "正式版 (Release)";
inline constexpr const char* build = "2026-11-17";

inline QString fullName() {
    return QString::fromLatin1(product) + QStringLiteral(" ")
         + QString::fromLatin1(version) + QStringLiteral(" ")
         + QString::fromUtf8(channel);
}
} // namespace releaseInfo
