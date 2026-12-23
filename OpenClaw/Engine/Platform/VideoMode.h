#pragma once

// The TV picture of the PS2 and the Dreamcast (Options > Graphics > TV picture):
// 50 Hz (PAL), 60 Hz (NTSC / PAL60) or 480p, and full or half frame rate.
// The game's speed never changes: its logic runs 60 steps a second whatever
// is shown (BaseGameApp::StepLoop) and the picture is interpolated between them.
// Other platforms: Supported() is false and nothing here does anything.

struct SDL_Renderer;

namespace VideoMode
{
    // Saved in port_settings.txt (video_mode); the numbers go to SDL's PS2
    // renderer too (platform/deps/patches/SDL-ps2-video-mode.patch).
    enum Mode { Auto = 0, Hz50 = 1, Hz60 = 2, P480 = 3 };

    bool Supported();
    // Before the window is made: the saved mode for the video driver.
    void BeforeWindow();
    // The list: pick a mode or the frame rate. A new mode is kept only when
    // confirmed within 10 s (a TV that cannot show it would stay black).
    void RunMenu(SDL_Renderer* pRenderer);
    // Half frame rate (30 / 25 a second): waits for the next frame's turn,
    // called before each game frame is shown.
    void PaceFrame();
    bool HalfRate();

    // How many logic steps one frame may do: 3, as before; at 50 Hz and at
    // half rate 4: 25 frames a second (half, or 50 Hz with every other frame
    // missed) need 2.4 on average and up to 3.4 - with 3 the game ran at 83 %.
    int MaxStepsPerFrame(SDL_Renderer* pRenderer);

    // Frames every `interval` vertical blanks. Separate from the hardware (tests).
    struct Pacer
    {
        bool started = false;
        unsigned next = 0;
        // Vertical blanks still to wait at `now` before this frame is shown.
        int Wait(unsigned now, int interval)
        {
            if (!started || (int)(now - next) >= interval || (int)(next - now) > interval)
            {
                started = true;   // first frame, or one that took too long: from now on
                next = now;
            }
            return (int)(next - now) > 0 ? (int)(next - now) : 0;
        }
        void Shown(int interval) { next += interval; }
    };
}
