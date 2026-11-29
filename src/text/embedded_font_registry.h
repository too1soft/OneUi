#pragma once
#include "include/core/SkFontMgr.h"
#include "include/core/SkString.h"
#include "include/core/SkTypeface.h"

namespace oneui::rendering {
void appendEmbeddedFont(sk_sp<SkTypeface> face, const SkString& alias, int lazyWeight = 0);
}
