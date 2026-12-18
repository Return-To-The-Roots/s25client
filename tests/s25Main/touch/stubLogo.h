// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Loader.h"
#include "ogl/glArchivItem_Bitmap_Direct.h"
#include <libsiedler2/Archiv.h>
#include <memory>

/// The test setup has no game files, so the logo of the menus is missing. This stands in for it: an image of the size
/// of the real logo (250x145) that draws nothing.
class StubLogo : public glArchivItem_Bitmap_Direct
{
public:
    RTTR_CLONEABLE(StubLogo)
    Extent getSize() const override { return Extent(250, 145); }
    DrawPoint getOrigin() const override { return DrawPoint(0, 0); }
    void drawFull(const DrawPoint&, unsigned) override {}
    void draw(Rect, Rect, unsigned) override {}
};

/// Stands in for a player portrait: 34x47 pixels like the real ones, draws nothing
class StubPortrait : public glArchivItem_Bitmap_Direct
{
public:
    RTTR_CLONEABLE(StubPortrait)
    Extent getSize() const override { return Extent(34, 47); }
    DrawPoint getOrigin() const override { return DrawPoint(0, 0); }
    void drawFull(const DrawPoint&, unsigned) override {}
    void draw(Rect, Rect, unsigned) override {}
};

/// Puts the stub in place of the logo (image 0 of "logo") while it lives
struct StubLogoScope
{
    StubLogoScope()
    {
        auto& archive = LOADER.getArchive("logo");
        archive.clear();
        archive.push(std::make_unique<StubLogo>());
    }
    ~StubLogoScope() { LOADER.getArchive("logo").clear(); }
    StubLogoScope(const StubLogoScope&) = delete;
    StubLogoScope& operator=(const StubLogoScope&) = delete;
};
