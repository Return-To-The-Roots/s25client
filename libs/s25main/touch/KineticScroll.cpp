// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/KineticScroll.h"
#include "driver/MouseCoords.h"
#include <algorithm>
#include <cmath>

namespace touch {

KineticScroll::KineticScroll() : touchSlop_(static_cast<float>(TOUCH_SCROLL_THRESHOLD)) {}

void KineticScroll::setMetrics(const float contentHeight, const float viewHeight)
{
    const float newContent = std::max(0.f, contentHeight);
    const float newView = std::max(0.f, viewHeight);
    // The same sizes again (a control tells them every frame) must not touch the offset: it may be beyond an end while
    // the content is dragged or springs back
    if(newContent == contentHeight_ && newView == viewHeight_)
        return;
    contentHeight_ = newContent;
    viewHeight_ = newView;
    offset_ = clampOffset(offset_);
    springTarget_ = clampOffset(springTarget_);
}

float KineticScroll::getMaxOffset() const
{
    return std::max(0.f, contentHeight_ - viewHeight_);
}

float KineticScroll::clampOffset(const float offset) const
{
    return std::clamp(offset, 0.f, getMaxOffset());
}

void KineticScroll::begin(const unsigned timeMs)
{
    stoppedByTouch_ = animating_ || springing_;
    animating_ = false;
    springing_ = false;
    velocity_ = 0.f;

    // Touching the content during a fling stops it, but the finger still starts a new drag. A tap that does not move
    // must not click (see WasStoppedByTouch).
    dragging_ = true;
    gesture_ = false;
    fingerDistance_ = Position(0, 0);
    fingerTrack_ = 0.f;
    samples_.clear();
    samples_.emplace_back(timeMs, fingerTrack_);
    lastTime_ = timeMs;
}

bool KineticScroll::drag(const Position& delta, const unsigned timeMs)
{
    if(!dragging_)
        return false;

    lastTime_ = timeMs;
    const float step = -static_cast<float>(delta.y);
    fingerTrack_ += step;
    if(!samples_.empty() && timeMs > samples_.back().first && timeMs - samples_.back().first > velocityWindowMs)
    {
        // Keep only the previous endpoint near the current time so a slow frame does not leave zero velocity
        auto prev = samples_.back();
        prev.first = timeMs - 16u;
        samples_.clear();
        samples_.push_back(prev);
    }
    if(step != 0.f && !samples_.empty())
    {
        // Discard pre-reversal samples only after a real direction change, not tiny lift-off jitter
        constexpr auto reboundThreshold = static_cast<float>(TOUCH_SCROLL_THRESHOLD);
        const auto byPos = [](const auto& a, const auto& b) { return a.second < b.second; };
        if(step < 0.f)
        {
            const auto peakIt = std::max_element(samples_.begin(), samples_.end(), byPos);
            if(peakIt->second - fingerTrack_ >= reboundThreshold)
                samples_.erase(samples_.begin(), peakIt);
        } else
        {
            const auto troughIt = std::min_element(samples_.begin(), samples_.end(), byPos);
            if(fingerTrack_ - troughIt->second >= reboundThreshold)
                samples_.erase(samples_.begin(), troughIt);
        }
    }
    samples_.emplace_back(timeMs, fingerTrack_);
    while(samples_.size() > 2 && timeMs > samples_.front().first && timeMs - samples_.front().first > velocityWindowMs
          && samples_[1].first < timeMs)
        samples_.pop_front();

    if(!gesture_)
    {
        // Moving back to the start does not make it a tap again, so only the distance from the start counts
        fingerDistance_ += delta;
        const float distance = std::hypot(static_cast<float>(fingerDistance_.x), static_cast<float>(fingerDistance_.y));
        const float slop =
          stoppedByTouch_ ? std::min(touchSlop_, static_cast<float>(TOUCH_SCROLL_THRESHOLD)) : touchSlop_;
        if(distance < slop)
            return false;
        // The content starts to follow the finger from here, without jumping by the slop
        gesture_ = true;
        return true;
    }

    // The finger moves the content in the opposite direction: up means "show lower content" (larger offset).
    offset_ = moveWithRubberBand(step);
    return true;
}

void KineticScroll::end(const unsigned timeMs)
{
    if(!dragging_)
        return;

    dragging_ = false;
    if(!samples_.empty() && timeMs > samples_.back().first && timeMs - samples_.back().first > velocityWindowMs)
        samples_.clear();
    samples_.emplace_back(timeMs, fingerTrack_);
    // Keep at least one earlier position when later samples only repeated the release position after a slow frame
    while(samples_.size() > 2 && timeMs > samples_.front().first && timeMs - samples_.front().first > velocityWindowMs
          && samples_[1].second != fingerTrack_ && samples_[1].first < timeMs)
        samples_.pop_front();

    // A tap did not move the content. If it stopped a spring beyond an end, the content still has to go back.
    if(!gesture_)
    {
        samples_.clear();
        if(offset_ != clampOffset(offset_))
            startSpring(clampOffset(offset_));
        return;
    }

    // Released beyond an end: the content springs back smoothly from rest without overshooting past the bound
    if(offset_ < 0.f)
        startSpring(0.f);
    else if(offset_ > getMaxOffset())
        startSpring(getMaxOffset());
    else
    {
        velocity_ = velocityFromSamples();
        if(std::abs(velocity_) >= minVelocity)
            animating_ = true;
    }
}

void KineticScroll::stop()
{
    dragging_ = false;
    animating_ = false;
    springing_ = false;
    velocity_ = 0.f;
    samples_.clear();
}

void KineticScroll::scrollBy(const int deltaPx)
{
    stop();
    offset_ = clampOffset(offset_ + static_cast<float>(deltaPx));
}

void KineticScroll::scrollTo(const float offset, const bool animated)
{
    const float target = clampOffset(offset);
    if(animated && std::abs(target - offset_) >= springStopDistance)
        startSpring(target);
    else
    {
        stop();
        offset_ = target;
    }
}

void KineticScroll::ensureVisible(const float top, const float height, const bool animated)
{
    if(top < offset_)
        scrollTo(top, animated);
    else if(top + height > offset_ + viewHeight_)
        scrollTo(top + height - viewHeight_, animated);
}

bool KineticScroll::update(const unsigned timeMs)
{
    if(dragging_ || (!animating_ && !springing_))
        return false;

    if(!lastTime_)
    {
        lastTime_ = timeMs;
        return true;
    }
    const int elapsed = static_cast<int>(timeMs) - static_cast<int>(*lastTime_);
    if(elapsed <= 0)
        return true;
    lastTime_ = timeMs;
    const float dt = static_cast<float>(std::min(elapsed, 1000));

    if(springing_)
    {
        // Critically damped spring: x(t) = (x0 + (v0 + w*x0) t) e^(-w t), exact for every frame time
        constexpr float w = springOmegaPerMs;
        const float x0 = offset_ - springTarget_;
        const float b = springVelocity_ + w * x0;
        const float decay = std::exp(-w * dt);
        const float x = (x0 + b * dt) * decay;
        springVelocity_ = (b - w * (x0 + b * dt)) * decay;
        offset_ = springTarget_ + x;
        if(std::abs(x) < springStopDistance && std::abs(springVelocity_) < springStopVelocity)
        {
            offset_ = springTarget_;
            springVelocity_ = 0.f;
            springing_ = false;
            return false;
        }
        return true;
    }

    // Closed form of v(t) = v0 * decelerationPerMs^t, so the result does not depend on the frame rate
    const float decay = std::pow(decelerationPerMs, dt);
    offset_ += velocity_ * (decay - 1.f) / std::log(decelerationPerMs);
    velocity_ *= decay;

    if(offset_ < 0.f || offset_ > getMaxOffset())
    {
        // The fling ran past an end: keep the overshoot and spring back from there
        const float target = offset_ < 0.f ? 0.f : getMaxOffset();
        const float carried = velocity_ * flingOvershootShare;
        animating_ = false;
        startSpring(target, carried);
        return true;
    }
    if(std::abs(velocity_) < minVelocity)
    {
        velocity_ = 0.f;
        animating_ = false;
        return false;
    }
    return true;
}

void KineticScroll::startSpring(const float target, const float velocity)
{
    springTarget_ = clampOffset(target);
    springVelocity_ = velocity;
    springing_ = true;
    animating_ = false;
    velocity_ = 0.f;
    lastTime_.reset();
}

float KineticScroll::moveWithRubberBand(const float movement) const
{
    const float maxOffset = getMaxOffset();
    const float dim = std::max(1.f, viewHeight_);
    constexpr float c = overscrollResistance;
    // Position the finger would give the content without the rubber band. Inverse of
    // shown = (1 - 1 / (raw * c / dim + 1)) * dim for the distance beyond an end.
    const auto toRaw = [&](const float shown) {
        const float share = std::min(shown / dim, 0.999f);
        return dim * (1.f / (1.f - share) - 1.f) / c;
    };
    const auto toShown = [&](const float raw) { return (1.f - 1.f / (raw * c / dim + 1.f)) * dim; };

    float raw = offset_;
    if(offset_ < 0.f)
        raw = -toRaw(-offset_);
    else if(offset_ > maxOffset)
        raw = maxOffset + toRaw(offset_ - maxOffset);
    raw += movement;

    if(raw < 0.f)
        return -toShown(-raw);
    if(raw > maxOffset)
        return maxOffset + toShown(raw - maxOffset);
    return raw;
}

float KineticScroll::velocityFromSamples() const
{
    if(samples_.size() < 2)
        return 0.f;

    const auto& first = samples_.front();
    const auto& last = samples_.back();
    const int elapsed = static_cast<int>(last.first) - static_cast<int>(first.first);
    if(elapsed <= 0)
        return 0.f;

    const float velocity = (last.second - first.second) / static_cast<float>(elapsed);
    return std::clamp(velocity, -maxVelocity, maxVelocity);
}

} // namespace touch
