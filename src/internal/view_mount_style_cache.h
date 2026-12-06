#pragma once

#include <string>

namespace oneui::internal {

// Retain a validated base for later independent mounts on this UI thread.
void retainViewMountStyles(const std::string& css);

// Ensure the shared external base CSS is compiled and retained in the prefix
// cache so sibling mounted views only parse their small view-scoped suffix.
void ensureViewMountBaseStyles(const std::string& css);

} // namespace oneui::internal
