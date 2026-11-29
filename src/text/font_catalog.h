#pragma once

#include "oneui/fonts.h"

class SkFontMgr;

namespace oneui::rendering {
std::vector<FontFamilyInfo> describeFontFamilies(SkFontMgr& manager);
std::vector<FontFamilyInfo> registeredFontFamilies();
}
