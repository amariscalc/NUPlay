/* Closing from the HOME menu. appletMainLoop() says so only once and is true again afterwards, so whichever loop hears it (a menu, a
 * message, an emulator inside NUPlay) would keep it from the others; it is remembered here. And the program must end itself then:
 * going back to the loader, or to NUPlay through it, leaves a black screen that only turning the console off ends.
 *
 * It ends as hbmenu does when it is closed: libounce closes everything, and then the process exits. But first it does what the
 * loader does when a program returns to it: kaiHEN's RO unmaps the code that the emulator made while it ran (JIT). RO keeps a view
 * of that code, which it can't remove once the process is gone: its memory would stay taken, and the next start of hbmenu, which
 * wants all of it, could stay black.
 *
 * The console gives no time for any of that unless it is asked to: without appletLockExit it ends a program that is closed at once.
 * With it, it waits for up to 15 seconds. The wait is given back at the very end, once the code is unmapped. The program then asks to
 * be ended (Exit) instead of ending itself, which the console would report as an error. */
#ifndef NUPLAY_CLOSING_H
#define NUPLAY_CLOSING_H
#include <switch.h>
static volatile bool closing_asked;
static AppletHookCookie closing_hook;
static Service closing_applet;  /* what asks the console to stop waiting: libounce closes its own before closing_exit */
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
/* the very last thing that runs, in the place of the return to the loader */
static void NX_NORETURN closing_exit(int result)
{
    (void)result;
    const Handle session = smGetServiceOverride(smEncodeName("ldr:ro"));  /* the loader's own: it is not closed here */
    if (session != INVALID_HANDLE) {
        Service ro;
        serviceCreate(&ro, session);
        ro.own_handle = 0;
        const u64 pid = 0;
        u64 count = 0;
        serviceDispatchInOut(&ro, 65012 /* KaihenRoCommand_ReleaseJitCode */, pid, count, .in_send_pid = true);
    }
    if (serviceIsActive(&closing_applet)) {
        serviceDispatch(&closing_applet, 2 /* UnlockExit */);
        if (R_SUCCEEDED(serviceDispatch(&closing_applet, 0 /* Exit */))) svcSleepThread(3000000000ULL);  /* the console ends it here */
    }
    svcExitProcess();
    __builtin_unreachable();
}
/* once the loops have ended: true if the program is being closed, and so must not open another */
static bool closing_end(void)
{
    appletUnhook(&closing_hook);
    if (closing_asked) {
        if (!serviceIsActive(&closing_applet)) serviceClone(appletGetServiceSession_SelfController(), &closing_applet);
        envSetExitFuncPtr(closing_exit);
    } else {
        appletUnlockExit();  /* the next program is in this same process */
    }
    return closing_asked;
}
#endif
