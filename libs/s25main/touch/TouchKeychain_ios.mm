// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "touch/TouchKeychain.h"
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#include <optional>

namespace {

NSString* serviceName()
{
    NSString* bundleId = NSBundle.mainBundle.bundleIdentifier;
    return bundleId.length > 0 ? [bundleId stringByAppendingString:@".lobby"] : @"org.rttr.s25client.lobby";
}

NSMutableDictionary* baseQuery(NSString* account)
{
    return [NSMutableDictionary dictionaryWithObjectsAndKeys:(__bridge id)kSecClassGenericPassword, (__bridge id)kSecClass,
                                                             serviceName(), (__bridge id)kSecAttrService, account,
                                                             (__bridge id)kSecAttrAccount, nil];
}

std::optional<std::string> readKeychainValue(NSString* account)
{
    NSMutableDictionary* query = baseQuery(account);
    query[(__bridge id)kSecReturnData] = @YES;
    query[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitOne;

    CFTypeRef result = nullptr;
    const OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
    if(status != errSecSuccess || !result)
    {
        if(result)
            CFRelease(result);
        return std::nullopt;
    }

    NSData* data = CFBridgingRelease(result);
    NSString* value = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if(!value)
        return std::nullopt;
    return std::string(value.UTF8String);
}

bool deleteKeychainValue(NSString* account)
{
    const OSStatus status = SecItemDelete((__bridge CFDictionaryRef)baseQuery(account));
    return status == errSecSuccess || status == errSecItemNotFound;
}

bool writeKeychainValue(NSString* account, const std::string& value)
{
    if(value.empty())
        return deleteKeychainValue(account);

    NSData* data = [NSData dataWithBytes:value.data() length:value.size()];
    const OSStatus lookup = SecItemCopyMatching((__bridge CFDictionaryRef)baseQuery(account), nullptr);
    if(lookup == errSecSuccess)
    {
        NSDictionary* update = @{(__bridge id)kSecValueData : data};
        return SecItemUpdate((__bridge CFDictionaryRef)baseQuery(account), (__bridge CFDictionaryRef)update)
               == errSecSuccess;
    }
    if(lookup != errSecItemNotFound)
        return false;

    NSMutableDictionary* add = baseQuery(account);
    add[(__bridge id)kSecValueData] = data;
    add[(__bridge id)kSecAttrAccessible] = (__bridge id)kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly;
    return SecItemAdd((__bridge CFDictionaryRef)add, nullptr) == errSecSuccess;
}

NSString* const lobbyNameAccount = @"lobby.name";
NSString* const lobbyPasswordAccount = @"lobby.password";

} // namespace

namespace touch::detail {

void loadKeychainLobbyCredentials(std::string& name, std::string& password)
{
    if(const auto storedName = readKeychainValue(lobbyNameAccount); storedName && !storedName->empty())
        name = *storedName;
    if(const auto storedPassword = readKeychainValue(lobbyPasswordAccount); storedPassword && !storedPassword->empty())
        password = *storedPassword;
}

bool saveKeychainLobbyCredentials(const std::string& name, const std::string& password, const bool savePassword)
{
    const bool nameSaved = writeKeychainValue(lobbyNameAccount, name);
    const bool passwordSaved =
      savePassword ? writeKeychainValue(lobbyPasswordAccount, password) : deleteKeychainValue(lobbyPasswordAccount);
    return nameSaved && passwordSaved;
}

} // namespace touch::detail
