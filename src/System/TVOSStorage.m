// tvOS-only persistent storage bridge (see tvos_storage.h). Stores each save
// file's bytes in NSUserDefaults, keyed by the file's Mac-style path, because
// the tvOS Caches directory that holds the preferences folder is purgeable.

#import <Foundation/Foundation.h>
#include <string.h>
#include "tvos_storage.h"

static NSString* MakeDefaultsKey(const char* key)
{
	if (!key)
		return nil;
	NSString* path = [NSString stringWithUTF8String:key];
	if (!path)
		return nil;
	return [@"io.jor.ottomatic.userdata" stringByAppendingString:path];
}

int TVOS_SaveUserData(const char* key, const void* header, long headerLength, const void* payload, long payloadLength)
{
	if (headerLength < 0 || payloadLength < 0
		|| (!header && headerLength != 0)
		|| (!payload && payloadLength != 0))
	{
		return kTVOSStorage_Error;
	}

	@autoreleasepool
	{
		NSString* defaultsKey = MakeDefaultsKey(key);
		if (!defaultsKey)
			return kTVOSStorage_Error;

		NSMutableData* blob = [NSMutableData dataWithCapacity:(NSUInteger)(headerLength + payloadLength)];
		if (headerLength > 0)
			[blob appendBytes:header length:(NSUInteger)headerLength];
		if (payloadLength > 0)
			[blob appendBytes:payload length:(NSUInteger)payloadLength];

		// NSUserDefaults persists asynchronously on its own; -synchronize is deprecated and not needed.
		[[NSUserDefaults standardUserDefaults] setObject:blob forKey:defaultsKey];
		return kTVOSStorage_OK;
	}
}

int TVOS_LoadUserData(const char* key, void* header, long headerLength, void* payload, long payloadLength)
{
	if (headerLength < 0 || payloadLength < 0
		|| (!header && headerLength != 0)
		|| (!payload && payloadLength != 0))
	{
		return kTVOSStorage_Error;
	}

	@autoreleasepool
	{
		NSString* defaultsKey = MakeDefaultsKey(key);
		if (!defaultsKey)
			return kTVOSStorage_Error;

		NSData* blob = [[NSUserDefaults standardUserDefaults] dataForKey:defaultsKey];
		if (!blob)
			return kTVOSStorage_NotFound;

		if ((long) blob.length != headerLength + payloadLength)
			return kTVOSStorage_Corrupt;

		if (headerLength > 0)
			memcpy(header, blob.bytes, (size_t) headerLength);
		if (payloadLength > 0)
			memcpy(payload, (const char*) blob.bytes + headerLength, (size_t) payloadLength);

		return kTVOSStorage_OK;
	}
}

void TVOS_DeleteUserData(const char* key)
{
	@autoreleasepool
	{
		NSString* defaultsKey = MakeDefaultsKey(key);
		if (defaultsKey)
			[[NSUserDefaults standardUserDefaults] removeObjectForKey:defaultsKey];
	}
}
