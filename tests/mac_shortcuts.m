#import <AppKit/AppKit.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>

void townDisableCloseShortcuts(void);

static NSMenuItem *findAction(NSMenu *menu, SEL action) {
    for (NSMenuItem *item in menu.itemArray) {
        if (item.action == action) return item;
        if (item.submenu) {
            NSMenuItem *match = findAction(item.submenu, action);
            if (match) return match;
        }
    }
    return nil;
}

static bool checkKey(NSWindow *window, NSString *letter, unsigned short code, SDL_Scancode expected) {
    const NSEventType types[] = {NSEventTypeKeyDown, NSEventTypeKeyUp};
    for (int i = 0; i < 2; ++i) {
        const NSEventType type = types[i];
        NSEvent *event = [NSEvent keyEventWithType:type location:NSZeroPoint
            modifierFlags:NSEventModifierFlagCommand timestamp:NSProcessInfo.processInfo.systemUptime
            windowNumber:window.windowNumber context:nil characters:letter charactersIgnoringModifiers:letter
            isARepeat:NO keyCode:code];
        [NSApp postEvent:event atStart:NO];
    }
    bool pressed = false, released = false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            fprintf(stderr, "Command-%s requested an exit\n", letter.UTF8String);
            return false;
        }
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == expected) pressed = true;
        if (event.type == SDL_EVENT_KEY_UP && event.key.scancode == expected) released = true;
    }
    if (!pressed || !released) fprintf(stderr, "Command-%s missed the game input queue\n", letter.UTF8String);
    return pressed && released;
}

static bool verifyShortcuts(SDL_Window *window) {
    SDL_RaiseWindow(window);
    SDL_SyncWindow(window);
    for (int i = 0; i < 100 && SDL_GetKeyboardFocus() != window; ++i) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    if (SDL_GetKeyboardFocus() != window) {
        fprintf(stderr, "Test window did not receive keyboard focus\n");
        return false;
    }
    NSMenuItem *quit = findAction(NSApp.mainMenu, @selector(terminate:));
    NSMenuItem *close = findAction(NSApp.mainMenu, @selector(performClose:));
    NSMenuItem *hide = findAction(NSApp.mainMenu, @selector(hide:));
    if (!quit || !close || !hide) return false;
    townDisableCloseShortcuts();
    if (quit.keyEquivalent.length || close.keyEquivalent.length || ![hide.keyEquivalent isEqualToString:@"h"] ||
        quit.action != @selector(terminate:) || close.action != @selector(performClose:)) return false;
    NSWindow *native = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    return native && checkKey(native, @"q", 12, SDL_SCANCODE_Q) && checkKey(native, @"w", 13, SDL_SCANCODE_W);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
        SDL_Window *window = SDL_CreateWindow("Shortcut test", 320, 200, 0);
        const bool ok = window && verifyShortcuts(window);
        if (!window) fprintf(stderr, "%s\n", SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return ok ? 0 : 1;
    }
}
