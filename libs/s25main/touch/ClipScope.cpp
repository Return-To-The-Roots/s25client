// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/ClipScope.h"
#include "Rect.h"
#include "driver/VideoInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "touch/ClipStack.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>

namespace touch {
namespace {
    ClipStack& clipStack()
    {
        static ClipStack stack;
        return stack;
    }
} // namespace

ClipRect makeClipRect(const Rect& rect)
{
    return ClipRect{rect.left, rect.top, std::max(rect.left, rect.right), std::max(rect.top, rect.bottom)};
}

ClipRect intersectClipRects(const ClipRect& first, const ClipRect& second)
{
    ClipRect result;
    result.left = std::max(first.left, second.left);
    result.top = std::max(first.top, second.top);
    result.right = std::max(result.left, std::min(first.right, second.right));
    result.bottom = std::max(result.top, std::min(first.bottom, second.bottom));
    return result;
}

ScissorBox toScissorBox(const ClipRect& rect, const float scaleFactor, const int framebufferWidth,
                        const int framebufferHeight)
{
    const int width = std::max(0, framebufferWidth);
    const int height = std::max(0, framebufferHeight);

    // Round outwards so a partly visible pixel is not cut off
    const int left = std::clamp(static_cast<int>(std::floor(rect.left * scaleFactor)), 0, width);
    const int right = std::clamp(static_cast<int>(std::ceil(rect.right * scaleFactor)), 0, width);
    const int top = std::clamp(static_cast<int>(std::floor(rect.top * scaleFactor)), 0, height);
    const int bottom = std::clamp(static_cast<int>(std::ceil(rect.bottom * scaleFactor)), 0, height);

    return ScissorBox{left, height - bottom, std::max(0, right - left), std::max(0, bottom - top)};
}

void ClipStack::push(const Rect& rect)
{
    ClipRect clipRect = makeClipRect(rect);
    if(!rects_.empty())
        clipRect = intersectClipRects(rects_.back(), clipRect);
    rects_.push_back(clipRect);
}

void ClipStack::pop()
{
    RTTR_Assert(!rects_.empty());
    rects_.pop_back();
}

const ClipRect& ClipStack::getCurrent() const
{
    RTTR_Assert(!rects_.empty());
    return rects_.back();
}

ClipScope::ClipScope(const Rect& viewRect) : active_(false)
{
    clipStack().push(viewRect);

    IVideoDriver* driver = VIDEODRIVER.isLoaded() ? VIDEODRIVER.getDriver() : nullptr;
    if(!driver || !driver->isOpenGL())
        return;

    glGetIntegerv(GL_SCISSOR_BOX, oldBox_.data());
    const Extent framebufferSize = VIDEODRIVER.getFramebufferSize();
    const ScissorBox box = toScissorBox(clipStack().getCurrent(), VIDEODRIVER.getGuiScale().scaleFactor(),
                                        framebufferSize.x, framebufferSize.y);
    glScissor(box.x, box.y, box.width, box.height);
    active_ = true;
}

ClipScope::~ClipScope()
{
    clipStack().pop();
    if(active_)
        glScissor(oldBox_[0], oldBox_[1], oldBox_[2], oldBox_[3]);
}

} // namespace touch
