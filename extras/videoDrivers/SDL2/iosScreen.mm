// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iosScreen.h"
#import <UIKit/UIKit.h>
#include <algorithm>
#include <cmath>

namespace {
/// Last frame of the on-screen keyboard (end of its animation) in the coordinates of the screen, valid while shown
CGRect keyboardFrame = CGRectZero;
bool keyboardShown = false;

UIWindow* findGameWindow()
{
    if(![NSThread isMainThread])
        return nil;

    UIWindow* fallback = nil;
    for(UIScene* scene in UIApplication.sharedApplication.connectedScenes)
    {
        if(![scene isKindOfClass:[UIWindowScene class]])
            continue;
        UIWindowScene* windowScene = (UIWindowScene*)scene;
        for(UIWindow* window in windowScene.windows)
        {
            if(window.isKeyWindow)
                return window;
            if(!fallback)
                fallback = window;
        }
    }
    return fallback;
}

unsigned toPoints(const CGFloat value)
{
    return static_cast<unsigned>(std::ceil(std::max<CGFloat>(0, value)));
}

bool hasFirstResponderInView(UIView* root)
{
    if(!root)
        return false;
    if([root isFirstResponder])
        return true;
    for(UIView* subview in root.subviews)
    {
        if(hasFirstResponderInView(subview))
            return true;
    }
    return false;
}

/// How far the keyboard reaches into the window from its bottom edge, in points. A floating keyboard of an iPad (not
/// docked at the bottom) covers no part of the bottom, so it counts as hidden.
CGFloat keyboardHeightInWindow(UIWindow* window)
{
    if(!keyboardShown || CGRectIsEmpty(keyboardFrame) || !hasFirstResponderInView(window))
        return 0;
    UIScreen* screen = window.windowScene.screen;
    if(!screen)
        return 0;
    const CGRect inWindow = [screen.coordinateSpace convertRect:keyboardFrame toCoordinateSpace:window.coordinateSpace];
    const CGRect bounds = window.bounds;
    if(CGRectGetMaxY(inWindow) < CGRectGetMaxY(bounds) - 1)
        return 0;
    return std::max<CGFloat>(0, CGRectGetMaxY(bounds) - CGRectGetMinY(inWindow));
}
} // namespace

namespace iosScreen {
ScreenInsets getSafeAreaInsets()
{
    UIWindow* window = findGameWindow();
    if(!window)
        return {};

    const UIEdgeInsets insets = window.safeAreaInsets;
    // The home indicator is auto-hidden, so reserve only a slim bottom clearance instead of the full 20-34 pt inset
    constexpr unsigned maxBottomInsetPt = 6;
    const unsigned bottom = std::min(toPoints(insets.bottom), maxBottomInsetPt);
    ScreenInsets result{toPoints(insets.top), toPoints(insets.left), bottom, toPoints(insets.right)};
    result.keyboard = toPoints(keyboardHeightInWindow(window));
    return result;
}

void startObservingKeyboard()
{
    static dispatch_once_t once;
    dispatch_once(&once, ^{
      NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
      // Both are posted on the main thread, while the event loop runs (SDL pumps it every frame)
      [center addObserverForName:UIKeyboardWillChangeFrameNotification
                          object:nil
                           queue:NSOperationQueue.mainQueue
                      usingBlock:^(NSNotification* note) {
                        keyboardFrame = [note.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue];
                        keyboardShown = true;
                      }];
      [center addObserverForName:UIKeyboardWillHideNotification
                          object:nil
                           queue:NSOperationQueue.mainQueue
                      usingBlock:^(NSNotification*) {
                        keyboardShown = false;
                      }];
    });
}
} // namespace iosScreen
