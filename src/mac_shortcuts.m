#import <AppKit/AppKit.h>

static void removeCloseShortcuts(NSMenu *menu) {
    for (NSMenuItem *item in menu.itemArray) {
        if (item.submenu) removeCloseShortcuts(item.submenu);
        if (item.keyEquivalentModifierMask != NSEventModifierFlagCommand) continue;
        if ((item.action == @selector(terminate:) && [item.keyEquivalent isEqualToString:@"q"]) ||
            (item.action == @selector(performClose:) && [item.keyEquivalent isEqualToString:@"w"]))
            item.keyEquivalent = @"";
    }
}

void townDisableCloseShortcuts(void) {
    removeCloseShortcuts(NSApp.mainMenu);
}
