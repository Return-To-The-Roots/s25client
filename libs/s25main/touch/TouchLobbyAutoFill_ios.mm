// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TouchLobbyAutoFill.h"
#import <UIKit/UIKit.h>
#include <algorithm>

namespace {

CGRect toViewRect(const touch::LobbyAutoFillRect& rect, const touch::LobbyAutoFillExtent& renderSize, UIView* hostView)
{
    if(!hostView || renderSize.x == 0 || renderSize.y == 0)
        return CGRectZero;
    const CGSize viewSize = hostView.bounds.size;
    if(viewSize.width <= 0 || viewSize.height <= 0)
        return CGRectZero;
    const CGFloat sx = viewSize.width / static_cast<CGFloat>(renderSize.x);
    const CGFloat sy = viewSize.height / static_cast<CGFloat>(renderSize.y);
    const CGFloat w = static_cast<CGFloat>(std::max(0, rect.right - rect.left)) * sx;
    const CGFloat h = static_cast<CGFloat>(std::max(0, rect.bottom - rect.top)) * sy;
    if(w <= 0 || h <= 0)
        return CGRectZero;
    return CGRectMake(static_cast<CGFloat>(rect.left) * sx, static_cast<CGFloat>(rect.top) * sy, w, h);
}

UIView* findHostView()
{
    UIView* keyFallback = nil;
    UIView* anyFallback = nil;
    for(UIScene* scene in UIApplication.sharedApplication.connectedScenes)
    {
        if(![scene isKindOfClass:[UIWindowScene class]])
            continue;
        auto* windowScene = static_cast<UIWindowScene*>(scene);
        for(UIWindow* win in windowScene.windows)
        {
            UIView* rootView = win.rootViewController.view;
            if(!rootView)
                continue;
            NSString* vcClass = NSStringFromClass([win.rootViewController class]);
            if([vcClass hasPrefix:@"SDL_"])
                return rootView;
            if(win.isKeyWindow)
                keyFallback = rootView;
            else if(!anyFallback)
                anyFallback = rootView;
        }
    }
    return keyFallback ? keyFallback : anyFallback;
}

void configureFieldTraits(UITextField* field, UITextContentType contentType, BOOL secure, UIReturnKeyType returnKey)
{
    field.backgroundColor = UIColor.clearColor;
    field.borderStyle = UITextBorderStyleNone;
    // Keep alpha = 1 so UIKit AutoFill recognizes both sibling fields while letting RttR draw the text itself
    field.alpha = 1.0;
    field.textColor = UIColor.clearColor;
    field.tintColor = UIColor.clearColor;
    field.font = [UIFont systemFontOfSize:14.0];
    field.textContentType = contentType;
    field.secureTextEntry = secure;
    field.keyboardType = UIKeyboardTypeDefault;
    field.returnKeyType = returnKey;
    field.autocapitalizationType = UITextAutocapitalizationTypeNone;
    field.autocorrectionType = UITextAutocorrectionTypeNo;
    field.spellCheckingType = UITextSpellCheckingTypeNo;
    field.smartQuotesType = UITextSmartQuotesTypeNo;
    field.smartDashesType = UITextSmartDashesTypeNo;
    field.smartInsertDeleteType = UITextSmartInsertDeleteTypeNo;
    field.enablesReturnKeyAutomatically = NO;
    if(@available(iOS 17.0, *))
        field.inlinePredictionType = UITextInlinePredictionTypeNo;
#ifdef __IPHONE_18_0
    if(@available(iOS 18.0, *))
        field.writingToolsBehavior = UIWritingToolsBehaviorNone;
#endif
}

std::string toStdString(NSString* str)
{
    if(!str)
        return {};
    const char* utf8 = [str UTF8String];
    return utf8 ? std::string(utf8) : std::string{};
}

} // namespace

@interface RttrLobbyAutoFillController : NSObject <UITextFieldDelegate>
- (void)updateWithState:(const touch::LobbyAutoFillState&)state;
- (void)clearOwner:(const void*)owner;
@end

@implementation RttrLobbyAutoFillController {
    UITextField* userField_;
    UITextField* passField_;
    const void* owner_;
    std::uint64_t lastFocusSerial_;
    std::string lastUserText_;
    std::string lastPassText_;
    touch::LobbyAutoFillState callbacks_;
    BOOL syncingFromCpp_;
    BOOL resigningInternally_;
}

- (instancetype)init
{
    if((self = [super init]))
    {
        userField_ = [[UITextField alloc] initWithFrame:CGRectZero];
        passField_ = [[UITextField alloc] initWithFrame:CGRectZero];
        configureFieldTraits(userField_, UITextContentTypeUsername, NO, UIReturnKeyNext);
        configureFieldTraits(passField_, UITextContentTypePassword, YES, UIReturnKeyGo);
        userField_.delegate = self;
        passField_.delegate = self;

        [userField_ addTarget:self action:@selector(fieldEditingChanged:) forControlEvents:UIControlEventEditingChanged];
        [passField_ addTarget:self action:@selector(fieldEditingChanged:) forControlEvents:UIControlEventEditingChanged];

        NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
        [center addObserver:self
                   selector:@selector(textDidChangeNotification:)
                       name:UITextFieldTextDidChangeNotification
                     object:userField_];
        [center addObserver:self
                   selector:@selector(textDidChangeNotification:)
                       name:UITextFieldTextDidChangeNotification
                     object:passField_];
    }
    return self;
}

- (void)dealloc
{
    [NSNotificationCenter.defaultCenter removeObserver:self];
}

- (void)attachToView:(UIView*)hostView
{
    if(!hostView)
        return;
    if(userField_.superview != hostView)
    {
        [userField_ removeFromSuperview];
        [hostView addSubview:userField_];
    }
    if(passField_.superview != hostView)
    {
        [passField_ removeFromSuperview];
        [hostView addSubview:passField_];
    }
}

- (void)pushFieldTextsToCpp
{
    if(syncingFromCpp_ || !owner_)
        return;

    const std::string curUser = toStdString(userField_.text);
    const std::string curPass = toStdString(passField_.text);
    if(curUser != lastUserText_)
    {
        lastUserText_ = curUser;
        if(callbacks_.onUserChanged)
            callbacks_.onUserChanged(curUser);
    }
    if(curPass != lastPassText_)
    {
        lastPassText_ = curPass;
        if(callbacks_.onPassChanged)
            callbacks_.onPassChanged(curPass);
    }
}

- (void)fieldEditingChanged:(id)sender
{
    (void)sender;
    [self pushFieldTextsToCpp];
}

- (void)textDidChangeNotification:(NSNotification*)notification
{
    (void)notification;
    [self pushFieldTextsToCpp];
}

- (void)textFieldDidBeginEditing:(UITextField*)textField
{
    if(syncingFromCpp_ || !owner_ || !callbacks_.onFocusChanged)
        return;
    if(textField == userField_)
        callbacks_.onFocusChanged(touch::LobbyAutoFillFocus::User);
    else if(textField == passField_)
        callbacks_.onFocusChanged(touch::LobbyAutoFillFocus::Password);
}

- (void)textFieldDidEndEditing:(UITextField*)textField
{
    (void)textField;
    [self pushFieldTextsToCpp];
    if(syncingFromCpp_ || resigningInternally_ || !owner_)
        return;
    const void* expectedOwner = owner_;
    __weak RttrLobbyAutoFillController* weakSelf = self;
    // Defer so switching focus directly between userField_ and passField_ does not flash Focus::None
    dispatch_async(dispatch_get_main_queue(), ^{
        RttrLobbyAutoFillController* strongSelf = weakSelf;
        if(!strongSelf || strongSelf->owner_ != expectedOwner || strongSelf->resigningInternally_)
            return;
        if(![strongSelf->userField_ isFirstResponder] && ![strongSelf->passField_ isFirstResponder])
        {
            if(strongSelf->callbacks_.onFocusChanged)
                strongSelf->callbacks_.onFocusChanged(touch::LobbyAutoFillFocus::None);
        }
    });
}

- (BOOL)textFieldShouldReturn:(UITextField*)textField
{
    [self pushFieldTextsToCpp];
    if(!owner_)
        return NO;
    if(textField == userField_)
    {
        if(callbacks_.onReturnPressed)
            callbacks_.onReturnPressed(touch::LobbyAutoFillFocus::User);
        return NO;
    }
    if(textField == passField_)
    {
        resigningInternally_ = YES;
        [passField_ resignFirstResponder];
        resigningInternally_ = NO;
        if(callbacks_.onReturnPressed)
            callbacks_.onReturnPressed(touch::LobbyAutoFillFocus::Password);
        return NO;
    }
    return NO;
}

- (void)updateWithState:(const touch::LobbyAutoFillState&)state
{
    if(!state.owner)
        return;

    const BOOL ownerChanged = (owner_ != state.owner);
    owner_ = state.owner;
    callbacks_ = state;

    UIView* hostView = findHostView();
    if(!hostView)
        return;
    [self attachToView:hostView];

    const CGRect userFrame = toViewRect(state.userRect, state.renderSize, hostView);
    const CGRect passFrame = toViewRect(state.passRect, state.renderSize, hostView);

    if(!CGRectEqualToRect(userField_.frame, userFrame))
        userField_.frame = userFrame;
    if(!CGRectEqualToRect(passField_.frame, passFrame))
        passField_.frame = passFrame;

    const BOOL showUser = state.visible && !state.userDisabled && !CGRectIsEmpty(userFrame);
    const BOOL showPass = state.visible && !state.passDisabled && !CGRectIsEmpty(passFrame);
    userField_.hidden = !showUser;
    userField_.userInteractionEnabled = showUser;
    passField_.hidden = !showPass;
    passField_.userInteractionEnabled = showPass;

    syncingFromCpp_ = YES;
    if(!userField_.markedTextRange)
    {
        NSString* nsUser = [NSString stringWithUTF8String:state.userText.c_str()];
        if(nsUser && ![userField_.text isEqualToString:nsUser])
            userField_.text = nsUser;
    }
    if(!passField_.markedTextRange)
    {
        NSString* nsPass = [NSString stringWithUTF8String:state.passText.c_str()];
        if(nsPass && ![passField_.text isEqualToString:nsPass])
            passField_.text = nsPass;
    }
    lastUserText_ = toStdString(userField_.text);
    lastPassText_ = toStdString(passField_.text);
    syncingFromCpp_ = NO;

    if(!state.visible)
    {
        resigningInternally_ = YES;
        if([userField_ isFirstResponder])
            [userField_ resignFirstResponder];
        if([passField_ isFirstResponder])
            [passField_ resignFirstResponder];
        resigningInternally_ = NO;
        return;
    }

    if(ownerChanged || state.focusSerial != lastFocusSerial_)
    {
        lastFocusSerial_ = state.focusSerial;
        if(state.focus == touch::LobbyAutoFillFocus::User && showUser)
        {
            if(![userField_ isFirstResponder])
                [userField_ becomeFirstResponder];
        } else if(state.focus == touch::LobbyAutoFillFocus::Password && showPass)
        {
            if(![passField_ isFirstResponder])
                [passField_ becomeFirstResponder];
        } else
        {
            resigningInternally_ = YES;
            if([userField_ isFirstResponder])
                [userField_ resignFirstResponder];
            if([passField_ isFirstResponder])
                [passField_ resignFirstResponder];
            resigningInternally_ = NO;
        }
    }
}

- (void)clearOwner:(const void*)owner
{
    if(owner_ != owner)
        return;
    resigningInternally_ = YES;
    if([userField_ isFirstResponder])
        [userField_ resignFirstResponder];
    if([passField_ isFirstResponder])
        [passField_ resignFirstResponder];
    resigningInternally_ = NO;

    userField_.hidden = YES;
    userField_.userInteractionEnabled = NO;
    passField_.hidden = YES;
    passField_.userInteractionEnabled = NO;
    [userField_ removeFromSuperview];
    [passField_ removeFromSuperview];

    syncingFromCpp_ = YES;
    userField_.text = @"";
    passField_.text = @"";
    syncingFromCpp_ = NO;

    owner_ = nullptr;
    lastFocusSerial_ = 0;
    lastUserText_.clear();
    lastPassText_.clear();
    callbacks_ = {};
}

@end

namespace {

RttrLobbyAutoFillController* controller()
{
    static RttrLobbyAutoFillController* instance = nil;
    if(!instance)
        instance = [[RttrLobbyAutoFillController alloc] init];
    return instance;
}

} // namespace

namespace touch {

bool hasNativeLobbyAutoFill()
{
    return true;
}

void updateLobbyAutoFill(const LobbyAutoFillState& state)
{
    dispatch_block_t block = ^{
        [controller() updateWithState:state];
    };
    if(NSThread.isMainThread)
        block();
    else
        dispatch_async(dispatch_get_main_queue(), block);
}

void clearLobbyAutoFill(const void* owner)
{
    if(!owner)
        return;
    dispatch_block_t block = ^{
        [controller() clearOwner:owner];
    };
    if(NSThread.isMainThread)
        block();
    else
        dispatch_async(dispatch_get_main_queue(), block);
}

} // namespace touch
