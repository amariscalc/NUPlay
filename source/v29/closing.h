/* Closing from the HOME menu. appletMainLoop() says so only once and is true again afterwards, so whichever loop hears it (a menu, a
 * message, an emulator inside NUPlay) would keep it from the others; it is remembered here. And the program must end itself then:
 * going back to the loader, or to NUPlay through it, leaves a black screen that only turning the console off ends.
 *
 * First it does what the loader does when a program returns to it: kaiHEN's RO unmaps the code that the emulator made while it ran
 * (JIT). RO keeps a view of that code, which it can't remove once the process is gone: its memory would stay taken, and the console
 * could not start another program.
 *
 * The console gives no time for any of that unless it is asked to: without appletLockExit it ends a program that is closed at once.
 * With it, it waits for up to 15 seconds. libounce then ends the program as it does an installed one: it closes everything and asks
 * the console to end the process. (A process that ends itself is reported as an error.) */
#ifndef NUPLAY_CLOSING_H
#define NUPLAY_CLOSING_H
#include <switch.h>
#ifdef __cplusplus
extern "C"
#else
extern
#endif
u32 __nx_applet_exit_mode;  /* libounce: 1 = the end of the program is the end of the process, also when a loader started it */
static volatile bool closing_asked;
static bool closing_self;  /* the player leaves NUPlay, opened from its own icon: there is no menu to go back to, and its loader would end
                            * the process itself, which the console reports as an error. It is closed as from the HOME menu. */
static AppletHookCookie closing_hook;
static void closing_seen(AppletHookType hook, void *param)
{
    (void)param;
    if (hook == AppletHookType_OnExitRequest) closing_asked = true;
}
static void closing_watch(void)
{
    appletHook(&closing_hook, closing_seen, NULL);
    appletLockExit();
}
static bool app_running(void) { return appletMainLoop() && !closing_asked; }
static void closing_release_code(void)
{
    const Handle session = smGetServiceOverride(smEncodeName("ldr:ro"));  /* the loader's own: it is not closed here */
    if (session == INVALID_HANDLE) return;
    Service ro;
    serviceCreate(&ro, session);
    ro.own_handle = 0;
    const u64 pid = 0;
    u64 count = 0;
    serviceDispatchInOut(&ro, 65012 /* KaihenRoCommand_ReleaseJitCode */, pid, count, .in_send_pid = true);
}
/* once the loops have ended: true if the program is being closed, and so must not open another */
static bool closing_end(void)
{
    appletUnhook(&closing_hook);
    if (closing_asked || closing_self) {
        closing_release_code();
        __nx_applet_exit_mode = 1;
    }
    appletUnlockExit();
    return closing_asked;
}
#endif
