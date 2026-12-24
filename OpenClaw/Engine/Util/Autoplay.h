#ifndef __AUTOPLAY_H__
#define __AUTOPLAY_H__
// Test runs on the desktop build: RECLAW_AUTOPLAY=<script> plays a scripted
// input sequence and logs Claw's movement (reclaw.log / stderr). See Autoplay.cpp.
#include <SDL2/SDL.h>
#include <cstdint>
namespace Autoplay
{
    bool Active();
    bool Exploring();                       // "explore" running: logic only, nothing drawn
    bool Fast();                            // RECLAW_FAST=1: no waiting for real time
    bool NoDraw();                          // RECLAW_FAST=2: also nothing drawn while a level runs
    // SDL_GetTicks(), in a test run the time of the logic steps: a busy computer
    // must not start the level some steps later than an idle one
    uint32_t ClockMs();
    // srand() for seeds made from pointers / the clock: in a test run the
    // same seed sequence every time (memory layout differs between builds
    // and physics modes, which changed every random choice after it)
    void Srand(unsigned long seed);
    unsigned StepSeed();                    // "steprand": the seed of this step (0: not used)
    void Tick(uint32_t ms);                 // once per fixed logic step, before the update
    void AfterRender(SDL_Renderer *r);      // after the frame is composed (screenshots)
}
#endif
