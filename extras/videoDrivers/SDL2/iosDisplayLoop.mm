// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iosDisplayLoop.h"
#import <CoreFoundation/CoreFoundation.h>
#import <QuartzCore/CADisplayLink.h>
#import <UIKit/UIKit.h>

@interface RttrDisplayLinkRunner : NSObject
- (instancetype)initWithStep:(bool (*)(void*))step userdata:(void*)userdata maxFps:(int)maxFps;
- (void)start;
- (void)stop;
- (void)setPreferredFrameRate:(int)fps;
@end

@implementation RttrDisplayLinkRunner {
    bool (*step_)(void*);
    void* userdata_;
    CADisplayLink* displayLink_;
    int maxFps_;
    int preferredFps_;
    BOOL stopped_;
    BOOL yieldPending_;
}

- (instancetype)initWithStep:(bool (*)(void*))step userdata:(void*)userdata maxFps:(int)maxFps
{
    if((self = [super init]))
    {
        step_ = step;
        userdata_ = userdata;
        maxFps_ = maxFps > 0 ? maxFps : 60;
        preferredFps_ = maxFps_;
    }
    return self;
}

- (void)start
{
    displayLink_ = [CADisplayLink displayLinkWithTarget:self selector:@selector(onTick:)];
    [self applyFrameRate];
    [displayLink_ addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)stop
{
    if(stopped_)
        return;
    stopped_ = YES;
    [displayLink_ invalidate];
    displayLink_ = nil;
    CFRunLoopStop(CFRunLoopGetMain());
}

- (void)setPreferredFrameRate:(int)fps
{
    const int target = (fps <= 0 || fps > maxFps_) ? maxFps_ : fps;
    if(target == preferredFps_)
        return;
    preferredFps_ = target;
    [self applyFrameRate];
}

- (void)applyFrameRate
{
    if(!displayLink_)
        return;
    if(@available(iOS 15.0, *))
    {
        const float rate = static_cast<float>(preferredFps_);
        displayLink_.preferredFrameRateRange = CAFrameRateRangeMake(rate, rate, rate);
    } else
    {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        displayLink_.preferredFramesPerSecond = preferredFps_;
#pragma clang diagnostic pop
    }
}

- (void)onTick:(CADisplayLink*)sender
{
    (void)sender;
    if(stopped_)
        return;
    const CFTimeInterval tickStart = CACurrentMediaTime();
    @autoreleasepool
    {
        if(!step_ || !step_(userdata_))
        {
            [self stop];
            return;
        }
    }
    // Yield one main run-loop turn for UIKit input when a tick overruns its frame budget
    const CFTimeInterval tickBudget = 1.0 / static_cast<CFTimeInterval>(preferredFps_ > 0 ? preferredFps_ : 60);
    if(!stopped_ && !yieldPending_ && (CACurrentMediaTime() - tickStart) >= tickBudget && displayLink_)
    {
        yieldPending_ = YES;
        displayLink_.paused = YES;
        __weak RttrDisplayLinkRunner* weakSelf = self;
        dispatch_async(dispatch_get_main_queue(), ^{
            RttrDisplayLinkRunner* strongSelf = weakSelf;
            if(!strongSelf || strongSelf->stopped_)
                return;
            strongSelf->yieldPending_ = NO;
            strongSelf->displayLink_.paused = NO;
        });
    }
}

@end

namespace iosDisplayLoop {

namespace {
    RttrDisplayLinkRunner* gRunner = nil;
    int gPendingFps = 0;
} // namespace

void run(bool (*step)(void*), void* userdata, int maxFps)
{
    RttrDisplayLinkRunner* runner = [[RttrDisplayLinkRunner alloc] initWithStep:step userdata:userdata maxFps:maxFps];
    gRunner = runner;
    if(gPendingFps > 0)
        [runner setPreferredFrameRate:gPendingFps];
    [runner start];
    CFRunLoopRun();
    [runner stop];
    gRunner = nil;
}

void setPreferredFrameRate(int fps)
{
    gPendingFps = fps;
    if(gRunner)
        [gRunner setPreferredFrameRate:fps];
}

} // namespace iosDisplayLoop
