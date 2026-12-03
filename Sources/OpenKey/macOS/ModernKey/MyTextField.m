//
//  MyTextField.m
//  OpenKey
//
//  Created by Tuyen on 7/30/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//

#import "MyTextField.h"
#include <Carbon/Carbon.h>

@implementation MyTextField {
    id eventMonitor;
}

- (void)drawRect:(NSRect)dirtyRect {
    [super drawRect:dirtyRect];
    
    // Drawing code here.
}

- (void)dealloc {
    if (eventMonitor != nil) {
        [NSEvent removeMonitor:eventMonitor];
        eventMonitor = nil;
    }
}

- (BOOL)becomeFirstResponder {
    BOOL okToChange = [super becomeFirstResponder];
    if (okToChange) {
        [self setKeyboardFocusRingNeedsDisplayInRect: [self bounds]];
        
        if (!eventMonitor) {
            __weak typeof(self) weakSelf = self;
            eventMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^(NSEvent *event) {
                __strong typeof(weakSelf) strongSelf = weakSelf;
                if (strongSelf != nil) {
                    strongSelf.LastKeyCode = event.keyCode;
                    const char *utf8 = event.characters.UTF8String;
                    strongSelf.LastKeyChar = (utf8 != NULL && utf8[0] != '\0') ? (unsigned char)utf8[0] : 0;
                }
                return event;
            }];
            
        }
    }
    return okToChange;
}

-(void) textDidEndEditing:(NSNotification *)notification {
    if (eventMonitor != nil) {
        [NSEvent removeMonitor:eventMonitor];
        eventMonitor = nil;
    }
}

- (void)textDidChange:(NSNotification *)notification {
    if (self.LastKeyCode == kVK_Space) {
        [self setStringValue:@"Space"];
        [self.Parent onMyTextFieldKeyChange:kVK_Space character:kVK_Space];
    } else if (self.LastKeyCode == kVK_Delete || self.LastKeyCode == kVK_ForwardDelete) {
        [self setStringValue:@""];
        [self.Parent onMyTextFieldKeyChange:0xFE character:0xFE];
    } else {
        [self setStringValue:@""];
        [self.Parent onMyTextFieldKeyChange:self.LastKeyCode character:self.LastKeyChar];
        [self setStringValue:[NSString stringWithFormat:@"%c", self.LastKeyChar]];
    }
}

-(void)setTextByChar:(unsigned short)chr {
    if (chr == kVK_Space) {
        [self setStringValue:@"Space"];
    } else if (chr == 0xFE) {
        [self setStringValue:@""];
    } else {
        NSString* str = [NSString stringWithFormat:@"%c", chr];
        [self setStringValue:str];
    }
}
@end
