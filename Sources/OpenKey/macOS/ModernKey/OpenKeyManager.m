//
//  OpenKeyManager.m
//  OpenKey
//
//  Created by Tuyen on 1/27/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//

#import "OpenKeyManager.h"

extern void OpenKeyInit(void);
extern void OpenKeyDeinit(void);

extern CGEventRef OpenKeyCallback(CGEventTapProxy proxy,
                                  CGEventType type,
                                  CGEventRef event,
                                  void *refcon);

extern NSString* ConvertUtil(NSString* str);

@interface OpenKeyManager ()

@end

@implementation OpenKeyManager {

}
static BOOL _isInited = NO;
static BOOL _usingAnnotatedTap = NO;

static CFMachPortRef      eventTap;
static CGEventMask        eventMask;
static CFRunLoopSourceRef runLoopSource;
static NSTimer           *tapWatchdogTimer;
static id<NSObject>       latencyActivityToken;

+(BOOL)isInited {
    return _isInited;
}

+(BOOL)isEventTapEnabled {
    return _isInited && eventTap != NULL && CFMachPortIsValid(eventTap) && CGEventTapIsEnabled(eventTap);
}

+(BOOL)isUsingAnnotatedTap {
    return _usingAnnotatedTap;
}

+(void)reenableEventTap {
    if (eventTap != NULL && CFMachPortIsValid(eventTap)) {
        CGEventTapEnable(eventTap, true);
    } else if (_isInited) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [self stopEventTap];
            [self initEventTap];
        });
    }
}

+(void)ensureEventTapActive {
    if (!_isInited) {
        return;
    }
    if (eventTap == NULL || !CFMachPortIsValid(eventTap)) {
        [self stopEventTap];
        [self initEventTap];
        return;
    }
    if (!CGEventTapIsEnabled(eventTap)) {
        CGEventTapEnable(eventTap, true);
    }
}

+(void)startTapWatchdog {
    if (tapWatchdogTimer != nil) {
        [tapWatchdogTimer invalidate];
        tapWatchdogTimer = nil;
    }
    tapWatchdogTimer = [NSTimer scheduledTimerWithTimeInterval:2.0
                                                       repeats:YES
                                                         block:^(NSTimer * _Nonnull timer) {
        [OpenKeyManager ensureEventTapActive];
    }];
    tapWatchdogTimer.tolerance = 0.5;
}

+(BOOL)initEventTap {
    if (_isInited) {
        [self ensureEventTapActive];
        return YES;
    }
    
    //init modernKey
    OpenKeyInit();
    
    // Create an event tap. Omit MouseDragged (up to 120Hz) to avoid WindowServer IPC stalls;
    // MouseDown is sufficient to reset typing sessions.
    eventMask = (CGEventMaskBit(kCGEventKeyDown) |
                 CGEventMaskBit(kCGEventKeyUp) |
                 CGEventMaskBit(kCGEventFlagsChanged) |
                 CGEventMaskBit(kCGEventLeftMouseDown) |
                 CGEventMaskBit(kCGEventRightMouseDown));
    
    // Register at kCGAnnotatedSessionEventTap so replacement events posted via
    // CGEventTapPostEvent enter the stream AFTER kCGSessionEventTap listeners
    // (such as Chrome Remote Desktop) and carry target PID/PSN without WindowServer IPC.
    _usingAnnotatedTap = YES;
    eventTap = CGEventTapCreate(kCGAnnotatedSessionEventTap,
                                kCGHeadInsertEventTap,
                                kCGEventTapOptionDefault,
                                eventMask,
                                OpenKeyCallback,
                                NULL);
    if (!eventTap) {
        _usingAnnotatedTap = NO;
        eventTap = CGEventTapCreate(kCGSessionEventTap,
                                    kCGTailAppendEventTap,
                                    kCGEventTapOptionDefault,
                                    eventMask,
                                    OpenKeyCallback,
                                    NULL);
    }
    
    if (!eventTap) {
        fprintf(stderr, "failed to create event tap\n");
        return NO;
    }
    
    _isInited = YES;
    
    // Create a run loop source.
    runLoopSource = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, eventTap, 0);
    
    // Add to the current run loop.
    CFRunLoopAddSource(CFRunLoopGetCurrent(), runLoopSource, kCFRunLoopCommonModes);
    
    // Enable the event tap.
    CGEventTapEnable(eventTap, true);

    if (latencyActivityToken == nil) {
        latencyActivityToken = [[NSProcessInfo processInfo] beginActivityWithOptions:(NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical)
                                                                              reason:@"Low-latency Vietnamese keyboard event tap"];
    }
    [self startTapWatchdog];
    
    return YES;
}

+(BOOL)stopEventTap {
    if (tapWatchdogTimer != nil) {
        [tapWatchdogTimer invalidate];
        tapWatchdogTimer = nil;
    }
    if (latencyActivityToken != nil) {
        [[NSProcessInfo processInfo] endActivity:latencyActivityToken];
        latencyActivityToken = nil;
    }
    if (_isInited) { //release all object
        if (runLoopSource != NULL) {
            CFRunLoopRemoveSource(CFRunLoopGetCurrent(), runLoopSource, kCFRunLoopCommonModes);
            CFRelease(runLoopSource);
            runLoopSource = NULL;
        }
        
        if (eventTap != NULL) {
            CGEventTapEnable(eventTap, false);
            CFMachPortInvalidate(eventTap);
            CFRelease(eventTap);
            eventTap = NULL;
        }
        
        OpenKeyDeinit();
        _usingAnnotatedTap = NO;
        _isInited = NO;
    }
    return YES;
}

+(NSArray*)getTableCodes {
    return [[NSArray alloc] initWithObjects:
            @"Unicode",
            @"TCVN3 (ABC)",
            @"VNI Windows",
            @"Unicode tổ hợp",
            @"Vietnamese Locale CP 1258", nil];
}

+(NSString*)getBuildDate {
    return [NSString stringWithUTF8String:__DATE__];
}

#pragma mark -Convert feature
+(BOOL)quickConvert {
    NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
    NSString *htmlString = [pasteboard stringForType:NSPasteboardTypeHTML];
    NSString *rawString = [pasteboard stringForType:NSPasteboardTypeString];
    bool converted = false;
    if (htmlString != nil) {
        htmlString = ConvertUtil(htmlString);
        converted = true;
    }
    if (rawString != nil) {
        rawString = ConvertUtil(rawString);
        converted = true;
    }
    if (converted) {
        [pasteboard clearContents];
        if (htmlString != nil)
            [pasteboard setString:htmlString forType:NSPasteboardTypeHTML];
        if (rawString != nil)
            [pasteboard setString:rawString forType:NSPasteboardTypeString];
        
        return YES;
    }
    return NO;
}

+(void)showMessage:(NSWindow*)window message:(NSString*)msg subMsg:(NSString*)subMsg {
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:msg];
    [alert setInformativeText:subMsg];
    [alert addButtonWithTitle:@"OK"];
    if (window) {
        [alert beginSheetModalForWindow:window completionHandler:^(NSModalResponse returnCode) {
        }];
    } else {
        [alert runModal];
    }
}

#pragma mark -AutoUpdate feature

+(void)checkNewVersion:(NSWindow*)parent callbackFunc:(CheckNewVersionCallback) callback {
    //load new version config
    NSURL *url = [NSURL URLWithString:@"https://raw.githubusercontent.com/tuyenvm/OpenKey/master/version.json"];
    [[[NSURLSession sharedSession] dataTaskWithURL:url completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
        BOOL hasValidVersion = NO;
        int versionCode = 0;
        int currentVersionCode = (int)[((NSString*)[[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleVersion"]) integerValue];
        NSString *versionName = nil;

        if (error == nil && [response isKindOfClass:[NSHTTPURLResponse class]] && ((NSHTTPURLResponse *)response).statusCode == 200 && data != nil) {
            NSError *jsonError = nil;
            id object = [NSJSONSerialization JSONObjectWithData:data options:0 error:&jsonError];
            if (jsonError == nil && [object isKindOfClass:[NSDictionary class]]) {
                id ver = [(NSDictionary *)object objectForKey:@"latestVersion"];
                if ([ver isKindOfClass:[NSDictionary class]]) {
                    id versionCodeObj = [(NSDictionary *)ver objectForKey:@"versionCode"];
                    id versionNameObj = [(NSDictionary *)ver objectForKey:@"versionName"];
                    if ([versionCodeObj respondsToSelector:@selector(integerValue)]) {
                        versionCode = (int)[versionCodeObj integerValue];
                        versionName = [versionNameObj isKindOfClass:[NSString class]] ? versionNameObj : @"";
                        hasValidVersion = YES;
                    }
                }
            }
        }

        dispatch_async(dispatch_get_main_queue(), ^{
            if (callback != nil) {
                callback();
            }
            if (hasValidVersion && (versionCode > currentVersionCode || callback != nil)) {
                [self showUpdateMessage:parent needUpdating:(versionCode > currentVersionCode) newVersion:versionName];
            } else if (!hasValidVersion && callback != nil) {
                [self showMessage:parent message:@"Không thể kiểm tra phiên bản mới" subMsg:@"Vui lòng kiểm tra kết nối mạng và thử lại sau."];
            }
        });
    }] resume];
}

+(void)showUpdateMessage:(NSWindow*)parent needUpdating:(BOOL)needUpdating newVersion:(NSString*)versionString {
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:(needUpdating ? [NSString stringWithFormat:@"OpenKey Có phiên bản mới (%@), bạn có muốn cập nhật không?", versionString] : @"Bạn đang dùng phiên bản mới nhất!")];
    [alert setInformativeText:(needUpdating ? @"Bấm 'Có' để cập nhật OpenKey." : @"")];
    
    if (!needUpdating) {
        [alert addButtonWithTitle:@"OK"];
    } else {
        [alert addButtonWithTitle:@"Có"];
        [alert addButtonWithTitle:@"Không"];
    }
    if (parent == nil) {
        [alert.window makeKeyAndOrderFront:nil];
        [alert.window setLevel:NSStatusWindowLevel];
        NSModalResponse res = [alert runModal];
        if (res == 1000 && needUpdating) {
            [self launchUpdateHelper];
        }
    } else {
        [alert beginSheetModalForWindow:parent completionHandler:^(NSModalResponse returnCode) {
            if (returnCode == 1000 && needUpdating) {
                [self launchUpdateHelper];
            }
        }];
    }
}

+(void)launchUpdateHelper {
    //check update app has exist or not
    NSError *copyError = nil;
    NSString* target = [NSString stringWithFormat:@"%@/OpenKeyUpdate.app", [self getApplicationSupportFolder]];
    [[NSFileManager defaultManager] removeItemAtPath:target error:&copyError];
    if (![[NSFileManager defaultManager] fileExistsAtPath:target]) {
        [[NSFileManager defaultManager] createDirectoryAtPath:[self getApplicationSupportFolder] withIntermediateDirectories:YES attributes:nil error:nil];
        
        if (![[NSFileManager defaultManager] copyItemAtPath:[self getUpdateBundlePath] toPath:target error:&copyError]) {
            NSLog(@"Error on copy: %@", copyError);
            return;
        }
    }
    
    if (![[NSFileManager defaultManager] fileExistsAtPath:target]) {
        return;
    }

    NSURL *url = [NSURL fileURLWithPath:target];
    NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
    config.arguments = @[@"yeah"];
    [[NSWorkspace sharedWorkspace] openApplicationAtURL:url
                                          configuration:config
                                      completionHandler:^(NSRunningApplication * _Nullable app, NSError * _Nullable error) {
        if (error == nil) {
            dispatch_async(dispatch_get_main_queue(), ^{
                [NSApp terminate:nil];
            });
        } else {
            NSLog(@"Error launching update helper: %@", error);
        }
    }];
}

+(NSString*)getApplicationSupportFolder {
    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
    NSString *applicationSupportDirectory = [paths firstObject];
    return [NSString stringWithFormat:@"%@/OpenKey", applicationSupportDirectory];
}

+(NSString*)getUpdateBundlePath {
    NSString *currentpath = [[NSBundle mainBundle] bundlePath];
    return [NSString stringWithFormat:@"%@/Contents/Library/LoginItems/OpenKeyUpdate.app", currentpath];
}
@end
