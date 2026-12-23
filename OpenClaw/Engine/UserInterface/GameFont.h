#pragma once

// Menu texts made of the game's own menu letters.
//
// The original game has no font file: every menu text is a picture. For the
// Polish and English releases, GameFont cuts single letters out of their menu
// pictures (in the player's CLAW.REZ, at start-up) and puts new texts together from them,
// so menu items the port adds look like the original ones. Nothing from the
// game is stored in the port: only where the letters are (GameFont.cpp).
//
// Letters cut from the release's menus: Polish A-Z without H Q V X plus Ó Ę Ś Ź;
// English A-Z without J Q X Z; German without J L Q V X Y, plus Ü; Spanish,
// Portuguese, Russian: about 40 letters in both cases. The rest is made the
// first time a text needs it (GameFont.cpp, "the whole font"): from another
// release the player has in data/<code>/, from the plain letter with the mark
// drawn on it (Ą, Ü, Ñ, Й...), or drawn whole from menufont.ttf in the
// game's colours and shading (Cyrillic for a Latin release, digits, ß, Æ...).
// Lower case is drawn as upper case, except in the Spanish, Portuguese and
// Russian releases, whose menus have small letters.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class Image;

namespace GameFont
{
    enum class Look
    {
        Normal,     // gold letters (an inactive menu item)
        Active,     // brighter letters with a light glow (selected item)
        Disabled,   // grey
    };

    // True when the menu pictures of a known release (Polish, English) are there.
    bool Available();
    // True when every letter of the text can be drawn.
    bool Covers(const std::string& utf8);

    // Every letter of the languages ReClaw knows, in rows, as a PNG (for the
    // player to look at). False when the letters are not there.
    bool ExportSheet(const std::string& path);
    // reclaw --menu-font <CLAW.REZ or Assets> <code> <out.png> [<code>=<data>...]:
    // the same without starting the game (the others: releases to take
    // missing letters from). Returns the exit code.
    int ExportFromData(const std::string& data, const std::string& code, const std::string& out,
                       const std::vector<std::pair<std::string, std::string>>& others);
    // Spanish, Portuguese, Russian releases: menu letters in both cases
    // (texts keep their case; some letters are missing - see Covers).
    bool MixedCase();
    // Forget the letters (other game data: Options > Language); they are cut
    // again from the new menu pictures when next needed.
    void Reset();

    // Rows the pictures have above the top of an original 35-pixel menu
    // picture (room for accents); menu items draw them that much higher.
    int ExtraTop();

    // underline: index of the letter to underline (-1 none, -2 the whole
    // text). Lines are separated by '|' and centred. nullptr when unavailable.
    std::shared_ptr<Image> Render(const std::string& utf8, Look look, int underline = 0);

    // The same as pixels (RGBA, 0xAABBGGRR) for composing bigger pictures.
    struct Pixels
    {
        int w = 0, h = 0;
        std::vector<uint32_t> px;
    };
    bool RenderPixels(const std::string& utf8, Look look, int underline, Pixels& out);
    std::shared_ptr<Image> ToImage(Pixels& pixels);

    // For composing screens: a smaller copy (percent of the size, pixels
    // averaged) and drawing one picture over another.
    Pixels Scale(const Pixels& p, int percent);
    Pixels Resize(const Pixels& p, int w, int h);
    void Paste(Pixels& dst, const Pixels& src, int x, int y);
    // A soft dark shadow under the letters, moved by (dx, dy), like the one
    // in the original menu pictures (for small texts, where the letters'
    // own shadow shrinks away). The picture grows by dx, dy.
    Pixels WithShadow(const Pixels& p, int dx, int dy, int alpha);

    // The selected look of one of the game's own menu pictures, made from its
    // normal picture the way the letters above are (a light glow instead of
    // the release's red rim), so all selected items look alike. Paths of
    // the two .PCX files; nullptr when they cannot be read.
    std::shared_ptr<Image> ActivePicture(const std::string& inactivePath, const std::string& activePath);
}

// Options > Graphics > Font: "Classic" (the game's own menu pictures and the
// letters above) or "ReClaw" (every menu text in the port's splash font,
// Cinzel Decorative, coloured like the original menu).
namespace MenuFont
{
    bool IsReclaw();
    void SetReclaw(bool on);
    // Options > Graphics > Font: "Shaded" - the game's letters (made by
    // GameFont) with a shadow like the menu pictures of the game have
    bool IsShaded();
    void SetShaded(bool on);

    // The text of one of the game's menu pictures (by its path), for drawing
    // it in the ReClaw font; nullptr for pictures that are not texts.
    const char* PictureText(const std::string& path, bool polish);
    // "NIESKOŃCZONA AMUNICJA: NIE" -> "Nieskończona amunicja: nie" (Polish:
    // sentence case; English: Title Case). The font's small letters are
    // small capitals.
    std::string Prettify(const std::string& upperUtf8, bool polish);
    // The value of a switch for a list: "WIDOK: SZEROKI" -> "Szeroki"
    std::string ValueName(const std::string& itemText);
    // look: 0 normal (gold), 1 selected (bright, glowing), 2 greyed out.
    // sizePx: letter size on the 640x480 menu. Lines are separated by '|'.
    std::shared_ptr<Image> Render(const std::string& utf8, int look, int sizePx);
    // The same as pixels, s times as large, for composing bigger pictures.
    bool RenderPixels(const std::string& utf8, int look, int sizePx, double s, GameFont::Pixels& out);

    // The font chosen now (0 Classic, 1 Shaded, 2 ReClaw): pictures of texts
    // that were made in another one are made again.
    int Current();
    // A text in the chosen font, whichever it is, percent: of the size of a
    // menu item. look as in Render. nullptr when the game's letters cannot
    // write it (the caller has another font then).
    std::shared_ptr<Image> InFont(const std::string& utf8, int look, int percent);
}
