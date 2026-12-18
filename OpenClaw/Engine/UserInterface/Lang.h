#pragma once

// Language of the texts this port adds (save state messages, controls,
// credits, race screens). The original game's own texts are images in
// CLAW.REZ; the port's texts follow the language of that REZ.
//
// Lang::Detect() picks it from the REZ (or from <Language> in config.xml:
// "auto", "pl" or "en"); until it runs, Polish is used.

#include <string>

namespace Lang
{
    enum Language
    {
        Polish,
        English,
    };

    // Polish or English base of the texts (Code() == "pl")
    Language Get();
    void Set(Language language);

    // config: value of <Language> ("auto"/"", "pl", "en", or the code of a
    // translation in lang/<code>/, e.g. "de": English plus that translation).
    void Detect(const std::string& config);

    // Language of the port's texts (folder name in lang/: "pl", "en",
    // "de"...): Options > Language > interface, or the game data's language.
    std::string Code();

    // Language of the game data (the release of CLAW.REZ): its menu letters
    // (GameFont) and pictures are in it.
    std::string DataCode();

    // The texts in another language than the game data (the menu letters
    // may lack some letters: those texts use an ordinary font).
    bool Mismatch();

    // Options > Language > interface: "auto" (as the game data) or a code.
    std::string InterfaceChoice();
    void SetInterface(const std::string& code);
    // lang/<code>/menu/strings.txt exists (pl and en are built in)
    bool HasTexts(const std::string& code);

    // The text for the current language. lang/<code>/menu/strings.txt can
    // replace any of them: lines "English text = translation" (the English
    // text is the key; \n for a new line; "quotes" keep spaces at the ends;
    // # starts a comment). scripts/make_lang_strings.py writes the list.
    const char* Tr(const char* polish, const char* english);

    // The font file for the port's own texts (screens, lists, the ReClaw
    // menu font): the splash font (Cinzel, Latin letters only), or for a
    // language in another script (Russian) the subtitles font (Droid Sans,
    // with Cyrillic).
    std::string TextFont();
}
