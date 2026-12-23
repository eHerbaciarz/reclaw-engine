#pragma once

// The small menu over a paused movie (Start / A / a tap while it plays):
//
//   Skip
//   Audio language: Polish      -> a page with the movies' languages
//   Subtitles: on / off
//   Subtitle language: Polish   -> the same (only with subtitles on)
//
// B goes back (from a page to the menu, from the menu to the movie); Start or
// a tap beside it: to the movie. The choices are the
// same settings as in Options (port_settings.txt).

#include <cstdint>
#include <functional>
#include <string>

struct SDL_Renderer;

namespace MovieMenu
{
    enum Action { Resume, Skip, Abort };

    struct Result
    {
        Action action = Resume;
        // Resume with another audio language (setting "movies" of
        // GameLanguages, not set yet); "" = no change.
        std::string audioLanguage;
    };

    // drawPicture: the movie's current picture and subtitles, not presented.
    // track / positionMs: the movie's subtitles, shown again after a change.
    Result Run(SDL_Renderer* pRenderer, const std::function<void()>& drawPicture,
               const std::string& track, uint32_t positionMs);

    // "Loading..." while the movie in the other language is wound forward.
    void ShowLoading(SDL_Renderer* pRenderer);
}
