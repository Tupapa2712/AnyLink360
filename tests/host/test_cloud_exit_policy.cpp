// SPDX-License-Identifier: GPL-3.0-or-later
// Host checks for the pure Cloud-exit-candidate policy (no console APIs).
#include <stdio.h>
#include <string.h>
#include <string>
#include "cloud_exit_policy.h"

static int g_checks = 0;
static int g_fails = 0;
static void ck(bool v, const char* why) {
    ++g_checks;
    if (!v) { ++g_fails; printf("FAIL: %s\n", why); }
}

int main() {
    // Defaults: every candidate off, documented default window.
    CloudExitFixConfig d = CloudExitFix_Defaults();
    ck(!d.all && !d.earlyNotify && !d.enetDetach && !d.enetSyncDetach &&
       !d.enetOffline && !d.btQuiesce && !d.usbQuiet && !d.delayResume,
       "defaults: every Cloud-exit candidate is off");
    ck(d.holdMs == kCloudExitHoldDefaultMs && d.holdMs == 12000u,
       "defaults: hold window is 12000 ms");

    // all expands to every candidate.
    CloudExitFixConfig a = CloudExitFix_Defaults();
    a.all = true;
    a = CloudExitFix_Effective(a);
    ck(a.earlyNotify && a.enetDetach && a.enetSyncDetach && a.enetOffline &&
       a.btQuiesce && a.usbQuiet && a.delayResume,
       "all enables all Cloud-exit candidates");

    // Hold window bounds are enforced.
    CloudExitFixConfig low = CloudExitFix_Defaults();
    low.holdMs = 1u;
    ck(CloudExitFix_Effective(low).holdMs == kCloudExitHoldMinMs &&
       kCloudExitHoldMinMs == 2000u, "hold window clamps below 2000 ms");
    CloudExitFixConfig high = CloudExitFix_Defaults();
    high.holdMs = 999999u;
    ck(CloudExitFix_Effective(high).holdMs == kCloudExitHoldMaxMs &&
       kCloudExitHoldMaxMs == 60000u, "hold window clamps above 60000 ms");
    CloudExitFixConfig mid = CloudExitFix_Defaults();
    mid.holdMs = 15000u;
    ck(CloudExitFix_Effective(mid).holdMs == 15000u, "hold window keeps in-range value");

    // Only a live Cloud session leaving a non-dashboard title runs the fix.
    ck(CloudExitFix_ShouldRun(true, 0x5454084Eu), "runs when a Cloud game exits");
    ck(CloudExitFix_ShouldRun(true, 0xFFFE4E50u), "runs for a non-dashboard title");
    ck(!CloudExitFix_ShouldRun(false, 0x5454084Eu), "does not run outside a Cloud session");
    ck(!CloudExitFix_ShouldRun(true, 0u), "does not run with an unknown leaving title");
    ck(!CloudExitFix_ShouldRun(true, 0xF5D10000u) &&
       !CloudExitFix_ShouldRun(true, 0xFFFE07D1u) &&
       !CloudExitFix_ShouldRun(true, 0xC0DE9999u),
       "does not run when the leaving title is already a dashboard");

    // Window arithmetic: active before end, inactive at/after end.
    const unsigned long end = CloudExitFix_WindowEnd(1000u, 5000u);
    ck(end == 6000u, "window end is now + hold");
    ck(CloudExitFix_WindowActive(end, 1000u) && CloudExitFix_WindowActive(end, 5999u),
       "window is active before its end");
    ck(!CloudExitFix_WindowActive(end, 6000u) && !CloudExitFix_WindowActive(end, 7000u),
       "window is inactive at and after its end");
    ck(!CloudExitFix_WindowActive(0u, 1000u), "zero end means no active window");
    ck(CloudExitFix_WindowEnd(0xFFFFFFF0u, 100u) != 0u,
       "window end never collides with the reserved zero value");
    // Only XBDM-like persistent users are kept; retail XNet users can be released.
    ck(CloudExitFix_ShouldForgetNicUser(false, 0x1Au), "unreadable user may be forgotten");
    ck(CloudExitFix_ShouldForgetNicUser(true, 0x1Au), "retail XNet filter 0x1A may be forgotten");
    ck(!CloudExitFix_ShouldForgetNicUser(true, 0x14u), "XBDM filter 0x14 is kept");
    ck(!CloudExitFix_ShouldForgetNicUser(true, 0x00u), "other readable user is kept");

    // X0. El 23 es ExSemaphoreObjectType, un dato.
    ck(kTitleTerminateOrdinal == 21u, "title terminate notification is xboxkrnl ordinal 21");
    ck(d.safe && CloudExitFix_Effective(d).safe, "safe exit is on by default");

    // Pause: whole session plus hold, restarted by another title change, cancelled by a new session.
    CloudPause p = { CLOUD_RUN, 0u };
    ck(CloudPause_OnTitle(p, false, true, 12000u, 100u) == CLOUD_ACT_NONE && p.state == CLOUD_RUN, "plain title change does nothing");
    ck(CloudPause_OnTitle(p, true, true, 12000u, 1000u) == CLOUD_ACT_PAUSE && p.state == CLOUD_IN_SESSION, "session pauses");
    ck(CloudPause_OnTitle(p, true, true, 12000u, 2000u) == CLOUD_ACT_NONE, "still in session: no second pause");
    ck(CloudPause_Tick(p, 900000u) == CLOUD_ACT_NONE, "the session has no time limit");
    ck(CloudPause_OnTitle(p, false, true, 12000u, 10000u) == CLOUD_ACT_NONE && p.state == CLOUD_LEAVING, "leaving keeps the pause");
    ck(CloudPause_Tick(p, 21999u) == CLOUD_ACT_NONE, "still paused inside the window");
    ck(CloudPause_OnTitle(p, false, true, 12000u, 21999u) == CLOUD_ACT_NONE, "new title inside the window");
    ck(CloudPause_Tick(p, 22001u) == CLOUD_ACT_NONE && CloudPause_Tick(p, 33998u) == CLOUD_ACT_NONE, "window restarted");
    ck(CloudPause_Tick(p, 33999u) == CLOUD_ACT_RESUME && p.state == CLOUD_RUN, "resumes once at the end");
    ck(CloudPause_Tick(p, 34000u) == CLOUD_ACT_NONE, "no second resume");
    CloudPause_OnTitle(p, true, true, 12000u, 40000u);
    CloudPause_OnTitle(p, false, true, 12000u, 41000u);
    ck(CloudPause_OnTitle(p, true, true, 12000u, 42000u) == CLOUD_ACT_NONE && p.state == CLOUD_IN_SESSION &&
       CloudPause_Tick(p, 60000u) == CLOUD_ACT_NONE, "back to Cloud inside the window: stays paused");
    ck(CloudPause_OnTitle(p, false, false, 12000u, 61000u) == CLOUD_ACT_RESUME && p.state == CLOUD_RUN, "without hold: resumes at once, as before");
    CloudPause_OnTitle(p, true, true, 12000u, 0xFFFFF000u);
    CloudPause_OnTitle(p, false, true, 12000u, 0xFFFFF000u);
    ck(CloudPause_Tick(p, 0x00000100u) == CLOUD_ACT_NONE && CloudPause_Tick(p, 0x00002000u) == CLOUD_ACT_RESUME, "tick wrap");

    ck(CloudExitFix_ForgetOnDetach(true, false, false, false), "outside Cloud the stale user is always dropped (#59)");
    ck(CloudExitFix_ForgetOnDetach(true, false, true, true) && !CloudExitFix_ForgetOnDetach(true, false, true, false),
       "in Cloud it follows cloud_exit_safe");
    ck(!CloudExitFix_ForgetOnDetach(true, true, true, true) && !CloudExitFix_ForgetOnDetach(false, false, false, true),
       "a healthy interface or a foreign user goes the normal way");

    CloudExitDiag g;
    memset(&g, 0, sizeof(g));
    g.titleId = 0x05AB81F0u;
    g.cloud = g.xinput = g.nic = true;
    g.xnetUsers = 2u;
    g.pause = CLOUD_IN_SESSION;
    g.beats = "principal=40 bluetooth=3";
    char line[520];
    CloudExitDiag_Format(g, line, sizeof(line));
    ck(std::string(line) == "[DIAG-EXIT] sale 0x05AB81F0 cloud=1 irql=0 ganchos: mec=0 guia=0 xinput=1 nic=1 red=0 "
                            "usuariosXNet=2 pausa=1 | cerrando=0 retirandoUsbEth=0 | ms sin latir: principal=40 bluetooth=3",
       "DIAG-EXIT line");
    const std::string longBeats(259, 'x');
    g.beats = longBeats.c_str();
    CloudExitDiag_Format(g, line, sizeof(line));
    ck(strlen(line) < 480u, "DIAG-EXIT fits in one log line");
    char tiny[16];
    CloudExitDiag_Format(g, tiny, sizeof(tiny));
    ck(strlen(tiny) == 15u, "DIAG-EXIT never overruns");

    printf("test_cloud_exit_policy: checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
