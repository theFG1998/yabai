extern struct event_loop g_event_loop;
extern enum mission_control_mode g_mission_control_mode;
extern volatile uint64_t __last_cmd_tab_time;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
static CONNECTION_CALLBACK(connection_handler)
{
    if (type == 1204) {
        event_loop_post(&g_event_loop, MISSION_CONTROL_ENTER, NULL, 0);
    } else if (type == 1327) {
        uint64_t sid; memcpy(&sid, data, sizeof(uint64_t));
        event_loop_post(&g_event_loop, SLS_SPACE_CREATED, (void *) (intptr_t) sid , 0);
    } else if (type == 1328) {
        uint64_t sid; memcpy(&sid, data, sizeof(uint64_t));
        event_loop_post(&g_event_loop, SLS_SPACE_DESTROYED, (void *) (intptr_t) sid, 0);
    } else if (type == 808) {
        uint32_t wid; memcpy(&wid, data, sizeof(uint32_t));
        event_loop_post(&g_event_loop, SLS_WINDOW_ORDERED, (void *) (intptr_t) wid, 0);
    } else if (type == 804) {
        uint32_t wid; memcpy(&wid, data, sizeof(uint32_t));
        event_loop_post(&g_event_loop, SLS_WINDOW_DESTROYED, (void *) (intptr_t) wid, 0);
    } else if (type == 1202) {
        __atomic_store_n(&__last_cmd_tab_time, read_os_timer(), __ATOMIC_RELEASE);
    }
}
#pragma clang diagnostic pop

enum mission_control_mode
{
    MISSION_CONTROL_MODE_INACTIVE           = 0,
    MISSION_CONTROL_MODE_SHOW               = 1,
    MISSION_CONTROL_MODE_SHOW_ALL_WINDOWS   = 2,
    MISSION_CONTROL_MODE_SHOW_FRONT_WINDOWS = 3,
    MISSION_CONTROL_MODE_SHOW_DESKTOP       = 4
};

static const char *mission_control_mode_str[] = {
    [MISSION_CONTROL_MODE_INACTIVE]           = "inactive",
    [MISSION_CONTROL_MODE_SHOW]               = "show",
    [MISSION_CONTROL_MODE_SHOW_ALL_WINDOWS]   = "show-all-windows",
    [MISSION_CONTROL_MODE_SHOW_FRONT_WINDOWS] = "show-front-windows",
    [MISSION_CONTROL_MODE_SHOW_DESKTOP]       = "show-desktop"
};

static struct {
    AXUIElementRef ref;
    AXObserverRef observer_ref;
    bool is_observing;
} g_mission_control_observer;

static CFStringRef kAXExposeShowAllWindows   = CFSTR("AXExposeShowAllWindows");
static CFStringRef kAXExposeShowFrontWindows = CFSTR("AXExposeShowFrontWindows");
static CFStringRef kAXExposeShowDesktop      = CFSTR("AXExposeShowDesktop");
static CFStringRef kAXExposeExit             = CFSTR("AXExposeExit");

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
static OBSERVER_CALLBACK(mission_control_notification_handler)
{
    if (CFEqual(notification, kAXExposeShowAllWindows)) {
        event_loop_post(&g_event_loop, MISSION_CONTROL_SHOW_ALL_WINDOWS, NULL, 0);
    } else if (CFEqual(notification, kAXExposeShowFrontWindows)) {
        event_loop_post(&g_event_loop, MISSION_CONTROL_SHOW_FRONT_WINDOWS, NULL, 0);
    } else if (CFEqual(notification, kAXExposeShowDesktop)) {
        event_loop_post(&g_event_loop, MISSION_CONTROL_SHOW_DESKTOP, NULL, 0);
    } else if (CFEqual(notification, kAXExposeExit)) {
        event_loop_post(&g_event_loop, MISSION_CONTROL_EXIT, NULL, 0);
    }
}
#pragma clang diagnostic pop

void mission_control_observe(void)
{
    if (!g_mission_control_observer.is_observing) {
        uint32_t pid = workspace_get_dock_pid();
        g_mission_control_observer.ref = AXUIElementCreateApplication(pid);

        if (pid && g_mission_control_observer.ref) {
            if (AXObserverCreate(pid, mission_control_notification_handler, &g_mission_control_observer.observer_ref) == kAXErrorSuccess) {
                AXObserverAddNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeShowAllWindows, NULL);
                AXObserverAddNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeShowFrontWindows, NULL);
                AXObserverAddNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeShowDesktop, NULL);
                AXObserverAddNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeExit, NULL);

                g_mission_control_observer.is_observing = true;
                CFRunLoopAddSource(CFRunLoopGetMain(), AXObserverGetRunLoopSource(g_mission_control_observer.observer_ref), kCFRunLoopDefaultMode);
            }
        }
    }
}

void mission_control_unobserve(void)
{
    if (g_mission_control_observer.is_observing) {
        AXObserverRemoveNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeShowAllWindows);
        AXObserverRemoveNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeShowFrontWindows);
        AXObserverRemoveNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeShowDesktop);
        AXObserverRemoveNotification(g_mission_control_observer.observer_ref, g_mission_control_observer.ref, kAXExposeExit);

        g_mission_control_observer.is_observing = false;
        CFRunLoopSourceInvalidate(AXObserverGetRunLoopSource(g_mission_control_observer.observer_ref));
        CFRelease(g_mission_control_observer.observer_ref);
        CFRelease(g_mission_control_observer.ref);
    }
}

static inline bool mission_control_is_active(void)
{
    return g_mission_control_mode != MISSION_CONTROL_MODE_INACTIVE;
}

// On macOS 27 WindowManager exposes mc.display directly under the application.
// For the Spaces bar identifiers see https://github.com/Hammerspoon/hammerspoon/blob/master/extensions/spaces/spaces.lua
static AXUIElementRef mission_control_copy_child(AXUIElementRef parent, CFStringRef identifier, uint32_t did)
{
    CFArrayRef children;
    if (AXUIElementCopyAttributeValue(parent, kAXChildrenAttribute, (CFTypeRef *)&children) != kAXErrorSuccess) return NULL;

    AXUIElementRef result = NULL;
    for (CFIndex i = 0; i < CFArrayGetCount(children); ++i) {
        AXUIElementRef child = CFArrayGetValueAtIndex(children, i);
        CFTypeRef value;
        if (AXUIElementCopyAttributeValue(child, kAXIdentifierAttribute, &value) != kAXErrorSuccess) continue;
        bool match = CFEqual(value, identifier);
        CFRelease(value);
        if (!match) continue;

        if (did) {
            if (AXUIElementCopyAttributeValue(child, CFSTR("AXDisplayID"), &value) != kAXErrorSuccess) continue;
            uint32_t display = 0;
            if (CFGetTypeID(value) == CFNumberGetTypeID()) CFNumberGetValue(value, kCFNumberSInt32Type, &display);
            CFRelease(value);
            if (display != did) continue;
        }

        result = CFRetain(child);
        break;
    }
    CFRelease(children);
    return result;
}

static bool mission_control_has_display(AXUIElementRef wm)
{
    AXUIElementRef display = mission_control_copy_child(wm, CFSTR("mc.display"), 0);
    if (!display) return false;
    CFRelease(display);
    return true;
}

static AXUIElementRef mission_control_copy_space_button(AXUIElementRef wm, uint32_t did, uint64_t sid)
{
    AXUIElementRef display = mission_control_copy_child(wm, CFSTR("mc.display"), did);
    if (!display) return NULL;
    AXUIElementRef spaces = mission_control_copy_child(display, CFSTR("mc.spaces"), 0);
    CFRelease(display);
    if (!spaces) return NULL;
    if (!sid) {
        AXUIElementRef add = mission_control_copy_child(spaces, CFSTR("mc.spaces.add"), 0);
        CFRelease(spaces);
        return add;
    }

    AXUIElementRef list = mission_control_copy_child(spaces, CFSTR("mc.spaces.list"), 0);
    CFRelease(spaces);
    if (!list) return NULL;

    // The buttons have no identifiers. Use the order on this display only,
    // including full-screen spaces, and wait for the two lists to agree.
    AXUIElementRef button = NULL;
    CFArrayRef buttons;
    if (AXUIElementCopyAttributeValue(list, kAXChildrenAttribute, (CFTypeRef *)&buttons) == kAXErrorSuccess) {
        int count = 0;
        uint64_t *ids = display_space_list(did, &count);
        if (ids && count == CFArrayGetCount(buttons)) {
            for (int i = 0; i < count; ++i) {
                if (ids[i] != sid) continue;
                button = CFRetain(CFArrayGetValueAtIndex(buttons, i));
                break;
            }
        }
        CFRelease(buttons);
    }
    CFRelease(list);
    return button;
}

static int mission_control_desktop_count(uint32_t did)
{
    int count = 0, desktops = 0;
    uint64_t *spaces = display_space_list(did, &count);
    for (int i = 0; i < count; ++i) {
        if (space_is_user(spaces[i])) ++desktops;
    }
    return desktops;
}

// A zero space id selects the add button. Otherwise select an existing space.
static enum space_op_error mission_control_select_space(uint32_t did, uint64_t sid)
{
    enum space_op_error result = sid ? SPACE_OP_ERROR_FOCUS_FAILED : SPACE_OP_ERROR_CREATE_FAILED;
    NSArray *apps = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.WindowManager"];
    if (apps.count != 1) return result;

    int before = sid ? 0 : mission_control_desktop_count(did);
    if (!sid && !before) return SPACE_OP_ERROR_MISSING_SRC;

    AXUIElementRef wm = AXUIElementCreateApplication([apps[0] processIdentifier]);
    if (!wm) return result;
    if (mission_control_has_display(wm)) {
        CFRelease(wm);
        return SPACE_OP_ERROR_IN_MISSION_CONTROL;
    }

    // The event loop is handling the request, so observe the AX tree directly.
    // Only press once, even if the display takes time to report the change.
    CoreDockSendNotification(CFSTR("com.apple.expose.awake"), 0);
    uint64_t deadline = read_os_timer() + read_os_freq();
    AXUIElementRef button = NULL;
    do {
        usleep(20000);
        button = mission_control_copy_space_button(wm, did, sid);
    } while (!button && read_os_timer() < deadline);

    if (button) {
        AXError error = AXUIElementPerformAction(button, kAXPressAction);
        CFRelease(button);
        debug("%s: display %u, space %llu, press result %d\n", __FUNCTION__, did, sid, error);
        if (error == kAXErrorSuccess || error == kAXErrorCannotComplete) {
            deadline = read_os_timer() + read_os_freq();
            do {
                if (sid ? display_space_id(did) == sid : mission_control_desktop_count(did) > before) {
                    result = SPACE_OP_ERROR_SUCCESS;
                    break;
                }
                usleep(20000);
            } while (read_os_timer() < deadline);
        }
    }

    // Selecting a desktop closes Mission Control automatically.
    if ((!sid || result != SPACE_OP_ERROR_SUCCESS) && mission_control_has_display(wm)) {
        CoreDockSendNotification(CFSTR("com.apple.expose.awake"), 0);
    }
    deadline = read_os_timer() + read_os_freq();
    while (mission_control_has_display(wm) && read_os_timer() < deadline) usleep(20000);
    CFRelease(wm);
    return result;
}
