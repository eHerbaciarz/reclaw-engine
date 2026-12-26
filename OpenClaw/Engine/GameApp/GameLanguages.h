#pragma once

// Language versions of the game data in the ReClaw folder:
//
//   data/CLAW.REZ (+ CLAW.FEC)      the usual place, one language (no folders)
//   data/pl/CLAW.REZ (+ CLAW.FEC)   Polish release
//   data/en/CLAW.REZ (+ CLAW.FEC)   English release
//   data/<code>/...                 any other release (de, fr, ...)
//
// Each sub-folder of data/ with CLAW.REZ (or an unpacked Assets folder) is
// one language; its name is the language code, also used for lang/<code>/.
// With several of them the player picks one in Options > Language; the choice
// is kept in save/config.xml (<Assets><Language>) and applied on the next
// start (the game data cannot be swapped while the game runs). The first
// start uses "en" when it is there. CLAW.REZ put straight into data/ still
// works as the only language.

#include <string>
#include <vector>

struct GameOptions;

namespace GameLanguages
{
    struct Entry
    {
        std::string code;      // folder name, lower case: "pl", "en"...
        std::string data;      // path of CLAW.REZ or of the Assets folder
    };

    // Startup, after config.xml is read: finds the language folders, picks
    // one (config, else "en", else the first) and points the options at its
    // data. A new choice is written to config.xml.
    void Setup(GameOptions* pOptions, const std::string& configPath);

    const std::vector<Entry>& Available();
    // The language being played ("" with data straight in data/).
    const std::string& Current();
    bool CanChoose();                       // more than one language

    // Name of a language in itself: "Polski", "English", "Deutsch"...
    std::string DisplayName(const std::string& code);
    // lower case; "ru-alt" (old name) -> "ru-bootleg"
    std::string Canon(const std::string& code);

    // Options > Language: the list; a new choice is saved for the next start.
    void RunMenu();
    // Saves a language for the next start (Options > Language page).
    void Choose(const std::string& code);

    // Options > Language: three items, each opens the list of its choices.
    //   "game"      - the game data language (data/<code>/), used on the next start
    //   "subtitles" - "auto" (as the game) or a language with subtitles
    //                 (lang/<code>/subtitles/, movies/*_<code>.srt); at once
    //   "movies"    - "auto" (the movies of the game data) or a data/<code>/
    //                 folder with CLAW.FEC, or movies/<code>/ (remastered); at once
    // The two last ones are kept in port_settings.txt.
    std::vector<std::string> Choices(const std::string& setting);
    std::string Choice(const std::string& setting);
    // (game: the next data language is used at once - SwitchNow)
    void Set(const std::string& setting, const std::string& next);
    // Name of a choice in the language of the menus ("Polish", "As the game").
    std::string ChoiceName(const std::string& code);
    // The list on the screen: the choice picked ("" = back or no change).
    std::string Pick(const std::string& setting);

    // The game data of language `code` now (from the main menu): saved for
    // the next start too. False when it could not be opened (nothing changes).
    // The caller rebuilds the menu.
    bool SwitchNow(const std::string& code);

    // The language of the subtitles (the game's when "auto").
    std::string SubtitleLanguage();
    // The chosen movie language ("" = as the game) and its data/<code>/ folder
    // ("" when it has none - only remastered movies in movies/<code>/).
    std::string MovieLanguage();
    std::string MovieDataFolder();
}
