/* Dreamcast: abort() (out of memory, an uncaught exception, a failed check)
   shows what happened and stays there. KallistiOS leaves the program instead:
   there is nothing to go back to after a start from a disc, so the console ran
   into garbage ("Fatal: SH4 exception when blocked" closed Flycast) and the
   reason was lost. Drawn with the BIOS font straight to the frame buffer - no
   memory is needed. The log is on the serial port. */
#include <stdio.h>
#include <arch/irq.h>
#include <arch/stack.h>
#include <dc/biosfont.h>
#include <dc/pvr.h>
#include <dc/spu.h>
#include <dc/video.h>
#include <kos/dbgio.h>

/* set by the new handler (Platform.cpp) */
int g_ReclawOutOfMemory = 0;

static void Line(int row, const char* text)
{
    bfont_draw_str(vram_s + (100 + row * 28) * 640 + 40, 640, 1, text);
}

void abort(void)
{
    static int s_Once = 0;
    irq_disable();
    if (!s_Once)
    {
        s_Once = 1;
        dbgio_write_str(g_ReclawOutOfMemory ? "ReClaw stopped: out of memory\n" : "ReClaw stopped: abort\n");
        arch_stk_trace(0);
        spu_disable();
        PVR_SET(PVR_RESET, PVR_RESET_ALL);
        PVR_SET(PVR_RESET, PVR_RESET_NONE);
        vid_set_mode(DM_640x480, PM_RGB565);
        vid_clear(20, 24, 48);
        Line(0, "ReClaw stopped");
        if (g_ReclawOutOfMemory)
        {
            Line(2, "Out of memory: this part of the game");
            Line(3, "does not fit in the Dreamcast's 16 MB yet.");
        }
        else
        {
            Line(2, "An error the game could not go on after.");
        }
        Line(5, "The reason is in the log (serial port).");
        Line(7, "Reset or switch off the console.");
    }
    for (;;) { }
}
