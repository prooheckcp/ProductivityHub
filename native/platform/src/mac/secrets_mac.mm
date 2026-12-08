#include <shiba/platform/secrets.hpp>

#import <Foundation/Foundation.h>
#import <Security/Security.h>

namespace shiba::platform {

namespace {

NSString* toNs(std::string_view s) {
  return [[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding];
}

NSMutableDictionary* baseQuery(std::string_view key, std::string_view service) {
  NSString* account = toNs(key);
  NSString* svc = toNs(service);
  if (!account || !svc) return nil;
  return [@{
    (__bridge id)kSecClass : (__bridge id)kSecClassGenericPassword,
    (__bridge id)kSecAttrService : svc,
    (__bridge id)kSecAttrAccount : account,
  } mutableCopy];
}

}  // namespace

bool setSecret(std::string_view key, std::string_view value, std::string_view service) {
  @autoreleasepool {
    NSMutableDictionary* query = baseQuery(key, service);
    if (!query) return false;
    NSData* data = [NSData dataWithBytes:value.data() length:value.size()];
    OSStatus status =
        SecItemUpdate((__bridge CFDictionaryRef)query, (__bridge CFDictionaryRef) @{(__bridge id)kSecValueData : data});
    if (status == errSecItemNotFound) {
      query[(__bridge id)kSecValueData] = data;
      query[(__bridge id)kSecAttrLabel] = toNs(service);
      status = SecItemAdd((__bridge CFDictionaryRef)query, nullptr);
    }
    return status == errSecSuccess;
  }
}

std::optional<std::string> getSecret(std::string_view key, std::string_view service) {
  @autoreleasepool {
    NSMutableDictionary* query = baseQuery(key, service);
    if (!query) return std::nullopt;
    query[(__bridge id)kSecReturnData] = @YES;
    query[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitOne;
    CFTypeRef result = nullptr;
    OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
    if (status != errSecSuccess || !result) return std::nullopt;
    NSData* data = (__bridge_transfer NSData*)result;
    return std::string(static_cast<const char*>(data.bytes), data.length);
  }
}

bool deleteSecret(std::string_view key, std::string_view service) {
  @autoreleasepool {
    NSMutableDictionary* query = baseQuery(key, service);
    if (!query) return false;
    OSStatus status = SecItemDelete((__bridge CFDictionaryRef)query);
    return status == errSecSuccess || status == errSecItemNotFound;
  }
}

bool secretsAvailable() { return true; }

}  // namespace shiba::platform
