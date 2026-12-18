// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iosBackground.h"
#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>

namespace {
/// Report the end of the background time this many seconds before the system suspends the app
constexpr NSTimeInterval timeRunningOutSeconds = 5;

UIBackgroundTaskIdentifier backgroundTask = UIBackgroundTaskInvalid;
bool timeRunningOutReported = false;
} // namespace

namespace iosBackground {

void beginTask()
{
    if(backgroundTask != UIBackgroundTaskInvalid)
        return;
    timeRunningOutReported = false;
    // Called on the main thread when the time is over. The app is suspended (or killed) if the task is not ended
    backgroundTask = [UIApplication.sharedApplication beginBackgroundTaskWithName:@"RTTR game"
                                                                expirationHandler:^{
                                                                  endTask();
                                                                }];
}

void endTask()
{
    if(backgroundTask == UIBackgroundTaskInvalid)
        return;
    [UIApplication.sharedApplication endBackgroundTask:backgroundTask];
    backgroundTask = UIBackgroundTaskInvalid;
}

bool isTimeRunningOut()
{
    if(backgroundTask == UIBackgroundTaskInvalid || timeRunningOutReported)
        return false;
    // Very large while the app is (still) in the foreground
    if(UIApplication.sharedApplication.backgroundTimeRemaining > timeRunningOutSeconds)
        return false;
    timeRunningOutReported = true;
    return true;
}

void setAudioKeepsAppAlive(bool keepAlive)
{
    // Changing the audio session can block for a while, so do it in the background
    // (on a serial queue to keep the order of the changes)
    static dispatch_queue_t queue = dispatch_queue_create("RTTR audio session category", DISPATCH_QUEUE_SERIAL);
    dispatch_async(queue, ^{
      AVAudioSession* session = AVAudioSession.sharedInstance;
      NSError* error = nil;
      // Playback keeps the app alive in the background while sound is played (also silence)
      // Ambient sounds are muted in the background and the app gets suspended as usual
      NSString* category = keepAlive ? AVAudioSessionCategoryPlayback : AVAudioSessionCategoryAmbient;
      if(![session setCategory:category
                          mode:AVAudioSessionModeDefault
                       options:AVAudioSessionCategoryOptionMixWithOthers
                         error:&error])
          NSLog(@"Failed to set the audio session category: %@", error);
    });
}

} // namespace iosBackground
