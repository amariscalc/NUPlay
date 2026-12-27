/* Closing from the HOME menu. appletMainLoop() says so only once and is true again afterwards, so whichever loop hears it (a menu, a
 * message, an emulator inside NUPlay) would keep it from the others; it is remembered here. And the program must end itself then:
 * going back to the loader, or to NUPlay through it, leaves a black screen that only turning the console off ends. */
#ifndef NUPLAY_CLOSING_H
#define NUPLAY_CLOSING_H
#include <switch.h>
extern u32 __nx_applet_exit_mode;  /* (libounce's: 1 ends the program instead of returning to the loader) */
static volatile bool closing_asked;
static AppletHookCookie closing_hook;
static void closing_seen(AppletHookType hook, void *param)
{
    (void)param;
    if (hook == AppletHookType_OnExitRequest) closing_asked = true;
}
static void closing_watch(void) { appletHook(&closing_hook, closing_seen, NULL); }
static bool app_running(void) { return appletMainLoop() && !closing_asked; }
/* once the loops have ended: true if the program is being closed, and so must not open another */
static bool closing_end(void)
{
    appletUnhook(&closing_hook);
    if (closing_asked) __nx_applet_exit_mode = 1;
    return closing_asked;
}
#endif
