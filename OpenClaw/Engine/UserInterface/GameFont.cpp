#include "GameFont.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include "../GameApp/BaseGameApp.h"
#include "../Graphics2D/Image.h"
#include "../Resource/ResourceMgr.h"
#include "../Resource/ResourceCache.h"
#include "../Resource/ResourceDirectory.h"
#include "../GameApp/GameLanguages.h"
#include "../Platform/Platform.h"
#include "../Resource/Miniz.h"
#include "Lang.h"

namespace
{
    // ------------------------------------------------------------------ data
    // Menu pictures of the Polish release (size checked before use) and the
    // columns of single letters in them (from scripts/menu_letters.py output).
    struct Source { const char* path; int w, h; };
    const Source kSourcesPl[] = {
        { "/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX", 245, 37 },               // 0 JEDEN GRACZ
        { "/STATES/MENU/IMAGES/MAIN/003_MULTIPLAYER.PCX", 393, 38 },                // 1 TRYB WIELOOSOBOWY
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/003_DIFFICULTY.PCX", 363, 35 },         // 2 POZIOM TRUDNOŚCI
        { "/STATES/MENU/IMAGES/MAIN/005_REPLAYMOVIES.PCX", 279, 36 },               // 3 ODTWÓRZ FILM
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/005_LOADCUSTOM.PCX", 307, 35 },    // 4 WCZYTAJ POZIOM
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/003_LOADGAME.PCX", 237, 35 },      // 5 WCZYTAJ GRĘ
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/007_AUDIO.PCX", 148, 35 },              // 6 DŹWIĘK
        { "/STATES/MENU/IMAGES/MAIN/008_OPTIONS.PCX", 112, 35 },                    // 7 OPCJE
        { "/STATES/MENU/IMAGES/MAIN/015_CREDITS.PCX", 156, 35 },                    // 8 TWÓRCY
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/012_PREVIOUSMENU.PCX", 158, 35 },       // 9 POWRÓT
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/013_MUSICON.PCX", 536, 35 },      // 10 MUZYKA:
    };
    // Picture with an underlined first letter (J of JEDEN GRACZ): the underline.
    int kUnderlineSource = 0;
    int kUnderlineX0 = 3, kUnderlineX1 = 39;

    struct GlyphRef { uint32_t code; int src, x0, x1; };
    const GlyphRef kGlyphsPl[] = {
        { 'A', 0, 174, 195 }, { 'B', 1, 72, 93 },   { 'C', 2, 321, 343 }, { 'D', 2, 224, 250 },
        { 'E', 0, 67, 89 },   { 'F', 3, 186, 208 }, { 'G', 0, 127, 149 }, { 'I', 4, 233, 245 },
        { 'J', 5, 142, 155 }, { 'K', 6, 118, 142 }, { 'L', 3, 222, 236 }, { 'M', 2, 114, 145 },
        { 'N', 2, 251, 277 }, { 'O', 1, 261, 286 }, { 'P', 7, 29, 49 },   { 'R', 3, 135, 157 },
        { 'S', 1, 243, 260 }, { 'T', 2, 153, 172 }, { 'U', 2, 199, 223 }, { 'W', 1, 103, 133 },
        { 'Y', 8, 130, 152 }, { 'Z', 5, 56, 78 },
        { 0x00D3, 9, 104, 129 },   // Ó
        { 0x0118, 6, 94, 117 },    // Ę
        { 0x015A, 2, 303, 320 },   // Ś
        { 0x0179, 6, 29, 50 },     // Ź
        { ':', 10, 151, 158 },
    };

    // English release: its menu letters touch each other, so the columns
    // were found at the narrowest points between letters (scripts/
    // menu_letters.py output of the English CLAW.REZ). No Q (its tail meets
    // the underline), no J X Z in the menus: J and Z are put together below.
    const Source kSourcesEn[] = {
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/007_AUDIO.PCX", 120, 35 },                   // 0 AUDIO
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/012_PREVIOUSMENU.PCX", 108, 35 },            // 1 BACK
        { "/STATES/MENU/IMAGES/MAIN/015_CREDITS.PCX", 164, 35 },                         // 2 CREDITS
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/003_DIFFICULTY.PCX", 220, 35 },              // 3 DIFFICULTY
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/001_NEWGAME.PCX", 204, 35 },            // 4 NEW GAME
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/003_GAMELOBBY.PCX", 244, 35 },           // 5 GAME LOBBY
        { "/STATES/MENU/IMAGES/MAIN/010_HELP.PCX", 100, 35 },                            // 6 HELP
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/003_LOADGAME.PCX", 220, 35 },           // 7 LOAD GAME
        { "/STATES/MENU/IMAGES/MAIN/003_MULTIPLAYER.PCX", 260, 38 },                     // 8 MULTIPLAYER
        { "/STATES/MENU/IMAGES/MAIN/008_OPTIONS.PCX", 164, 35 },                         // 9 OPTIONS
        { "/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX", 292, 37 },                    // 10 SINGLE PLAYER
        { "/STATES/MENU/IMAGES/MAIN/012_QUIT.PCX", 96, 41 },                             // 11 QUIT
        { "/STATES/MENU/IMAGES/MAIN/005_REPLAYMOVIES.PCX", 300, 36 },                    // 12 REPLAY MOVIES
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/009_UPLOADSCORES.PCX", 304, 35 },       // 13 UPLOAD SCORES
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/001_LEVELRACING.PCX", 272, 35 },         // 14 LEVEL RACING
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/GAMELOBBY/001_YES.PCX", 76, 35 },        // 15 YES
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/001_SOUNDON.PCX", 544, 35 },           // 16 SOUND: ON
    };
    const GlyphRef kGlyphsEn[] = {
        { 'A', 0, 4, 29 }, { 'B', 1, 5, 27 }, { 'C', 2, 4, 28 }, { 'D', 3, 4, 28 }, { 'E', 4, 176, 198 },
        { 'F', 3, 42, 63 }, { 'G', 5, 5, 28 }, { 'H', 6, 4, 30 }, { 'I', 3, 30, 41 }, { 'K', 1, 76, 102 },
        { 'L', 7, 4, 23 }, { 'M', 8, 5, 34 }, { 'N', 4, 5, 27 }, { 'O', 9, 5, 31 }, { 'P', 10, 149, 169 },
        { 'R', 12, 6, 29 }, { 'S', 10, 8, 28 }, { 'T', 11, 68, 89 }, { 'U', 13, 4, 27 },
        { 'V', 14, 51, 72 }, { 'W', 4, 54, 84 }, { 'Y', 15, 4, 26 }, { ':', 16, 127, 134 },
    };

    // English menus of other releases (the Japanese one: SINGLE PLAY,
    // OPTION, CREDIT...): only the pictures they share with the English
    // release (checked: the same pixels), the missing letters cut from them
    // the same way. No V W (V is put together; W stays out).
    const Source kSourcesEnShared[] = {
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/007_AUDIO.PCX", 120, 35 },                   // 0 AUDIO
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/012_PREVIOUSMENU.PCX", 108, 35 },            // 1 BACK
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/003_DIFFICULTY.PCX", 220, 35 },              // 2 DIFFICULTY
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/003_GAMELOBBY.PCX", 244, 35 },           // 3 GAME LOBBY
        { "/STATES/MENU/IMAGES/MAIN/010_HELP.PCX", 100, 35 },                            // 4 HELP
        { "/STATES/MENU/IMAGES/MAIN/012_QUIT.PCX", 96, 41 },                             // 5 QUIT
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/009_UPLOADSCORES.PCX", 304, 35 },       // 6 UPLOAD SCORES
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/GAMELOBBY/001_YES.PCX", 76, 35 },        // 7 YES
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/001_SOUNDON.PCX", 544, 35 },           // 8 SOUND: ON
    };
    const GlyphRef kGlyphsEnShared[] = {
        { 'A', 0, 4, 29 }, { 'B', 1, 5, 27 }, { 'C', 2, 100, 121 }, { 'D', 2, 4, 28 }, { 'E', 4, 31, 53 },
        { 'F', 2, 42, 63 }, { 'G', 3, 5, 28 }, { 'H', 4, 4, 30 }, { 'I', 2, 30, 41 }, { 'K', 1, 76, 102 },
        { 'L', 4, 55, 74 }, { 'M', 3, 55, 84 }, { 'N', 8, 174, 196 }, { 'O', 0, 92, 115 }, { 'P', 4, 76, 95 },
        { 'R', 6, 231, 255 }, { 'S', 6, 159, 179 }, { 'T', 5, 68, 89 }, { 'U', 6, 4, 27 }, { 'Y', 7, 4, 26 },
        { ':', 8, 127, 134 },
    };

    // German release: the same letters as the English one, in 400-pixel
    // pictures with the text centred (columns from the release's menu
    // pictures, cut at the narrowest points between the letters).
    const Source kSourcesDe[] = {
        { "/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX", 400, 36 },                   // 0 EIN SPIELER
        { "/STATES/MENU/IMAGES/MAIN/003_MULTIPLAYER.PCX", 400, 36 },                    // 1 MEHRERE SPIELER
        { "/STATES/MENU/IMAGES/MAIN/005_REPLAYMOVIES.PCX", 400, 36 },                   // 2 FILME ANSEHEN
        { "/STATES/MENU/IMAGES/MAIN/008_OPTIONS.PCX", 400, 36 },                        // 3 OPTIONEN
        { "/STATES/MENU/IMAGES/MAIN/012_QUIT.PCX", 400, 36 },                           // 4 BEENDEN
        { "/STATES/MENU/IMAGES/MAIN/015_CREDITS.PCX", 400, 36 },                        // 5 NACHSPANN
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/003_DIFFICULTY.PCX", 400, 36 },             // 6 SCHWIERIGKEIT
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/005_CONTROLS.PCX", 400, 36 },               // 7 STEUERUNG
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/012_PREVIOUSMENU.PCX", 400, 36 },           // 8 ZURÜCK
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/001_SOUNDON.PCX", 544, 35 },          // 9 KLANG: AN
    };
    const GlyphRef kGlyphsDe[] = {
        { 'E', 0, 104, 122 }, { 'I', 0, 124, 134 }, { 'N', 0, 136, 157 }, { 'S', 0, 167, 181 }, { 'P', 0, 183, 199 },
        { 'R', 0, 273, 292 }, { 'M', 1, 54, 80 }, { 'H', 1, 102, 125 }, { 'F', 2, 74, 92 }, { 'A', 2, 181, 200 },
        { 'O', 3, 121, 141 }, { 'T', 3, 162, 179 }, { 'B', 4, 127, 145 }, { 'D', 4, 209, 229 }, { 'C', 5, 150, 169 },
        { 'W', 6, 135, 162 }, { 'G', 6, 230, 251 }, { 'K', 6, 253, 274 }, { 'U', 7, 163, 183 }, { 'Z', 8, 135, 152 },
        { 0x00DC, 8, 198, 219 }, { ':', 9, 102, 106 },
    };

    // Spanish release: its own menu font, small letters too (mixed case).
    const Source kSourcesEs[] = {
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/001_SOUNDON.PCX", 548, 23 },    // 0 Sonido:
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/007_AUDIO.PCX", 100, 26 },            // 1 Audio
        { "/STATES/MENU/IMAGES/MAIN/015_CREDITS.PCX", 144, 26 },                  // 2 Créditos
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/005_DETAIL.PCX", 280, 26 },   // 3 Detalle: mínimo
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/006_CHATMACROS.PCX", 240, 26 },   // 4 Editar macros
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/007_SAVEGAME.PCX", 280, 33 },    // 5 Guardar el juego
        { "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/001_NEWGAME.PCX", 216, 31 },     // 6 Juego nuevo
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/013_MUSICON.PCX", 548, 23 },    // 7 Música:
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/001_LEVELRACING.PCX", 256, 26 },  // 8 Nivelar carrera
        { "/STATES/MENU/IMAGES/MAIN/008_OPTIONS.PCX", 156, 32 },                  // 9 Opciones
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/008_PREVIOUSMENU.PCX", 152, 31 }, // 10 Regresar
        { "/STATES/MENU/IMAGES/MAIN/012_QUIT.PCX", 304, 33 },                     // 11 Terminar el juego
        { "/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX", 188, 33 },             // 12 Un jugador
        { "/STATES/MENU/IMAGES/MAIN/003_MULTIPLAYER.PCX", 284, 33 },              // 13 Varios jugadores
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/009_AMBIENTON.PCX", 344, 23 },  // 14 Ambiente: activado
        { "/STATES/MENU/IMAGES/MAIN/005_REPLAYMOVIES.PCX", 368, 33 },             // 15 Volver a ver películas
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/006_DETAIL.PCX", 280, 26 },   // 16 Detalle: máximo
        { "/STATES/MENU/IMAGES/MAIN/010_HELP.PCX", 108, 33 },                     // 17 Ayuda
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/010_DISPLAY.PCX", 228, 26 },          // 18 Visualización
    };
    const GlyphRef kGlyphsEs[] = {
        { ':', 0, 105, 111 }, { 'A', 1, 0, 23 }, { 'C', 2, 0, 22 }, { 'D', 3, 1, 25 }, { 'E', 4, 0, 22 },
        { 'G', 5, 0, 24 }, { 'J', 6, 0, 20 }, { 'M', 7, 1, 25 }, { 'N', 8, 1, 23 }, { 'O', 9, 0, 24 },
        { 'R', 10, 1, 25 }, { 'S', 0, 1, 18 }, { 'T', 11, 0, 22 }, { 'U', 12, 1, 24 }, { 'V', 13, 0, 24 },
        { 'a', 13, 26, 43 }, { 'b', 14, 51, 66 }, { 'c', 15, 280, 297 }, { 'd', 12, 130, 149 }, { 'e', 13, 247, 263 },
        { 'g', 12, 91, 110 }, { 'i', 13, 60, 69 }, { 'j', 12, 54, 67 }, { 'l', 15, 46, 54 }, { 'm', 11, 58, 88 },
        { 'n', 12, 26, 44 }, { 'o', 12, 151, 169 }, { 'p', 15, 217, 236 }, { 'r', 12, 171, 183 }, { 's', 13, 91, 106 },
        { 't', 2, 91, 104 }, { 'u', 12, 69, 89 }, { 'v', 15, 56, 75 }, { 'x', 16, 195, 213 }, { 'y', 17, 24, 43 },
        { 'z', 18, 119, 135 }, { 0x00E1, 16, 176, 193 }, { 0x00E9, 2, 39, 56 }, { 0x00ED, 15, 269, 278 }, { 0x00F3, 18, 187, 205 },
        { 0x00FA, 7, 27, 45 },
    };

    // Portuguese release: its own menu font, small letters too (mixed case).
    const Source kSourcesPt[] = {
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/001_SOUNDON.PCX", 500, 33 },    // 0 Som: ligado
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/007_AUDIO.PCX", 100, 26 },            // 1 Audio
        { "/STATES/MENU/IMAGES/MAIN/015_CREDITS.PCX", 144, 26 },                  // 2 Créditos
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/005_DETAIL.PCX", 244, 26 },   // 3 Detalhe: baixo
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/006_CHATMACROS.PCX", 240, 26 },   // 4 Editar macros
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/009_FRONT.PCX", 296, 33 },    // 5 Frente: ligada
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/013_MUSICON.PCX", 544, 33 },    // 6 Música: ligada
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/001_LEVELRACING.PCX", 340, 26 },  // 7 Nível de dificuldade
        { "/STATES/MENU/IMAGES/MAIN/008_OPTIONS.PCX", 124, 32 },                  // 8 Opções
        { "/STATES/MENU/IMAGES/MAIN/012_QUIT.PCX", 68, 25 },                     // 9 Sair
        { "/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX", 196, 33 },             // 10 Um jogador
        { "/STATES/MENU/IMAGES/MAIN/003_MULTIPLAYER.PCX", 284, 33 },              // 11 Vários jogadores
        { "/STATES/MENU/IMAGES/MAIN/005_REPLAYMOVIES.PCX", 420, 26 },             // 12 Exibir filmes novamente
        { "/STATES/MENU/IMAGES/MAIN/010_HELP.PCX", 100, 33 },                     // 13 Ajuda
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/005_VOICEON.PCX", 248, 33 },    // 14 Voz: ligada
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/010_DISPLAY.PCX", 148, 33 },          // 15 Exibição
    };
    const GlyphRef kGlyphsPt[] = {
        { ':', 0, 75, 82 }, { 'A', 1, 0, 23 }, { 'C', 2, 0, 22 }, { 'D', 3, 0, 24 }, { 'E', 4, 0, 22 },
        { 'F', 5, 1, 21 }, { 'M', 6, 1, 30 }, { 'N', 7, 1, 24 }, { 'O', 8, 1, 25 }, { 'S', 9, 0, 20 },
        { 'U', 10, 1, 25 }, { 'V', 11, 2, 26 }, { 'a', 12, 293, 311 }, { 'b', 12, 56, 75 }, { 'c', 7, 206, 224 },
        { 'd', 10, 139, 158 }, { 'e', 11, 247, 263 }, { 'f', 12, 116, 124 }, { 'g', 10, 100, 119 }, { 'h', 3, 90, 109 },
        { 'i', 11, 62, 71 }, { 'j', 10, 65, 78 }, { 'l', 12, 139, 150 }, { 'm', 10, 27, 55 }, { 'n', 12, 231, 250 },
        { 'o', 10, 80, 98 }, { 'p', 8, 27, 45 }, { 'r', 10, 180, 192 }, { 's', 11, 93, 108 }, { 't', 12, 386, 399 },
        { 'u', 13, 36, 55 }, { 'v', 12, 272, 291 }, { 'x', 3, 203, 222 }, { 'z', 14, 47, 64 }, { 0x00E1, 11, 28, 45 },
        { 0x00E3, 15, 108, 125 }, { 0x00E7, 8, 47, 65 }, { 0x00E9, 2, 39, 56 }, { 0x00ED, 7, 26, 34 }, { 0x00F5, 8, 67, 84 },
        { 0x00FA, 6, 32, 51 },
    };

    // Russian release (Russobit-M, translated by Revolt Games): its menus in
    // capitals of their own (Cyrillic, gold), every button picture 300 px wide.
    // No Ш, Ъ, Ю in them (drawn, see "the whole font").
    const Source kSourcesRu[] = {
        { "/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX", 300, 36 },             // 0 ОДИНОЧНАЯ ИГРА
        { "/STATES/MENU/IMAGES/MAIN/003_MULTIPLAYER.PCX", 300, 36 },              // 1 СЕТЕВАЯ ИГРА
        { "/STATES/MENU/IMAGES/MAIN/005_REPLAYMOVIES.PCX", 300, 36 },             // 2 ПОВТОР ВИДЕО
        { "/STATES/MENU/IMAGES/MAIN/008_OPTIONS.PCX", 300, 36 },                  // 3 НАСТРОЙКИ
        { "/STATES/MENU/IMAGES/MAIN/010_HELP.PCX", 300, 36 },                     // 4 ПОМОЩЬ
        { "/STATES/MENU/IMAGES/MAIN/012_QUIT.PCX", 300, 36 },                     // 5 ВЫХОД
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/003_DIFFICULTY.PCX", 300, 36 },       // 6 СЛОЖНОСТЬ
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/010_DISPLAY.PCX", 300, 36 },          // 7 ГРАФИКА
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/EDIT/003_INFO.PCX", 300, 35 },        // 8 ИНФОРМАЦИЯ
        { "/STATES/MENU/IMAGES/MAIN/REPLAYMOVIES/007_MOVIETHREE.PCX", 320, 35 },  // 9 ПОБЕГ
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/007_AUDIO.PCX", 300, 36 },            // 10 ЗВУК
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/013_AREA.PCX", 548, 35 },     // 11 РАЗМЕР ЭКРАНА:
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/005_DETAIL.PCX", 400, 35 },   // 12 ДЕТАЛИЗАЦИЯ: НИЗКАЯ
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/001_DEPTH.PCX", 400, 35 },    // 13 ГЛУБИНА ЦВЕТА: 8 БИТ
        { "/STATES/MENU/IMAGES/MAIN/QUIT/005_AREYOUSURE.PCX", 320, 35 },          // 14 ЗАКОНЧИТЬ ИГРУ?
    };
    const GlyphRef kGlyphsRu[] = {
        { '8', 13, 296, 313 }, { ':', 12, 228, 237 }, { '?', 14, 283, 297 }, { 0x0410, 0, 159, 178 },
        { 0x0411, 9, 152, 170 }, { 0x0412, 1, 110, 128 }, { 0x0413, 0, 230, 244 }, { 0x0414, 0, 31, 50 },
        { 0x0415, 1, 58, 74 }, { 0x0416, 6, 117, 142 }, { 0x0417, 10, 111, 127 }, { 0x0418, 0, 51, 73 },
        { 0x0419, 3, 174, 196 }, { 0x041A, 3, 197, 215 }, { 0x041B, 6, 78, 98 }, { 0x041C, 4, 125, 149 },
        { 0x041D, 0, 74, 95 }, { 0x041E, 0, 13, 29 }, { 0x041F, 2, 39, 60 }, { 0x0420, 0, 246, 263 },
        { 0x0421, 1, 41, 57 }, { 0x0422, 1, 75, 91 }, { 0x0423, 10, 147, 165 }, { 0x0424, 7, 134, 155 },
        { 0x0425, 5, 143, 163 }, { 0x0426, 8, 193, 212 }, { 0x0427, 0, 115, 136 }, { 0x0429, 4, 169, 195 },
        { 0x042B, 5, 115, 141 }, { 0x042C, 4, 197, 215 }, { 0x042D, 11, 140, 156 }, { 0x042F, 0, 180, 199 },
    };

    // Russian bootleg release (the Russian menus of the Crazy Hook package,
    // pictures as large as the English ones): small letters too (mixed case).
    const Source kSourcesRuBootleg[] = {
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/AUDIO/001_SOUNDON.PCX", 544, 35 },    // 0 Звук: Вкл
        { "/STATES/MENU/IMAGES/MAIN/015_CREDITS.PCX", 164, 35 },                  // 1 Авторы
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/010_DISPLAY.PCX", 160, 35 },          // 2 Графика
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/009_FRONT.PCX", 352, 35 },    // 3 Передний план: Да
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/007_AUDIO.PCX", 120, 35 },            // 4 Звук
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/001_EDITPLAYERS.PCX", 264, 35 },      // 5 Игроки
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/006_CHATMACROS.PCX", 256, 35 },   // 6 Макросы
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/005_DETAIL.PCX", 252, 35 },   // 7 Графика: Низкая
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/016_MOVIES.PCX", 396, 35 },   // 8 Видео: Обычное
        { "/STATES/MENU/IMAGES/MAIN/005_REPLAYMOVIES.PCX", 300, 36 },             // 9 Повтор видео
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/013_AREA.PCX", 548, 35 },     // 10 Размер игрового поля:
        { "/STATES/MENU/IMAGES/MAIN/003_MULTIPLAYER.PCX", 260, 38 },              // 11 Сетевая игра
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/DISPLAY/015_MOVIES.PCX", 396, 35 },   // 12 Видео: Упрощенное
        { "/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX", 292, 37 },             // 13 Одиночная игра
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/003_DIFFICULTY.PCX", 220, 35 },       // 14 Сложность игры
        { "/STATES/MENU/IMAGES/MAIN/MULTIPLAYER/008_PREVIOUSMENU.PCX", 108, 35 }, // 15 Назад
        { "/STATES/MENU/IMAGES/MAIN/008_OPTIONS.PCX", 164, 35 },                  // 16 Установки
        { "/STATES/MENU/IMAGES/MAIN/010_HELP.PCX", 100, 35 },                     // 17 Помощь
        { "/STATES/MENU/IMAGES/MAIN/OPTIONS/005_CONTROLS.PCX", 200, 35 },         // 18 Управление
        { "/STATES/MENU/IMAGES/MAIN/012_QUIT.PCX", 96, 41 },                     // 19 Выход
    };
    const GlyphRef kGlyphsRuBootleg[] = {
        { ':', 0, 54, 57 }, { 0x0410, 1, 36, 53 }, { 0x0412, 0, 75, 90 }, { 0x0413, 2, 30, 44 }, { 0x0414, 3, 193, 209 },
        { 0x0417, 4, 33, 44 }, { 0x0418, 5, 88, 104 }, { 0x041C, 6, 73, 93 }, { 0x041D, 7, 122, 138 }, { 0x041E, 8, 93, 109 },
        { 0x041F, 9, 66, 82 }, { 0x0420, 10, 2, 15 }, { 0x0421, 11, 61, 76 }, { 0x0423, 12, 93, 109 }, { 0x0430, 13, 149, 159 },
        { 0x0431, 8, 111, 122 }, { 0x0432, 11, 115, 126 }, { 0x0433, 13, 195, 204 }, { 0x0434, 13, 66, 78 }, { 0x0435, 11, 78, 88 },
        { 0x0436, 14, 59, 76 }, { 0x0437, 15, 47, 56 }, { 0x0438, 13, 80, 92 }, { 0x0439, 3, 98, 109 }, { 0x043A, 16, 116, 127 },
        { 0x043B, 14, 33, 44 }, { 0x043C, 17, 34, 51 }, { 0x043D, 13, 94, 106 }, { 0x043E, 13, 108, 119 }, { 0x043F, 18, 50, 62 },
        { 0x0440, 13, 206, 217 }, { 0x0441, 16, 39, 49 }, { 0x0442, 11, 90, 101 }, { 0x0443, 4, 58, 69 }, { 0x0444, 2, 71, 87 },
        { 0x0445, 19, 45, 56 }, { 0x0447, 13, 121, 133 }, { 0x0449, 17, 66, 83 }, { 0x044B, 19, 28, 43 }, { 0x044C, 17, 85, 95 },
        { 0x044F, 13, 161, 171 },
    };

    // The tables of the release in use (Build()).
    const Source* kSources = kSourcesPl;
    int kSourceCount = 0;
    const GlyphRef* kGlyphs = kGlyphsPl;
    int kGlyphCount = 0;
    bool g_English = false;
    // Releases whose menus use small letters too (Spanish, Portuguese,
    // Russian bootleg): texts keep their case, letters hang below the line.
    bool g_MixedCase = false;

    // The baseline sits on row 27 of a text picture, like in the original
    // 35-pixel menu pictures, so new items line up with the original ones.
    const int kAbove = 35;          // canvas rows above the baseline
    const int kOriginalAbove = 27;  // ... in the original menu pictures
    const int kBelow = 9;           // and below (descenders, underline)
    const int kSpace = 10;          // width of a space
    const int kLineGap = 4;         // between lines
    const int kPad = 3;             // room for the glow

    // ------------------------------------------------------------- pictures
    struct Pic
    {
        int w = 0, h = 0;
        std::vector<uint32_t> px;   // RGBA, alpha 0 = transparent
        int baseline = 0;
        bool Opaque(int x, int y) const { return (px[y * w + x] >> 24) != 0; }
    };

    struct Glyph
    {
        int w = 0;
        std::vector<uint32_t> px;   // w x (kAbove + kBelow), baseline at row kAbove
    };

    bool g_Tried = false;
    bool g_Ok = false;
    std::vector<Pic> g_Pics;
    std::map<uint32_t, Glyph> g_Glyphs;
    Glyph g_Underline;              // 1 column wide, kBelow rows

    bool DecodePcx(const char* data, size_t size, Pic& pic)
    {
        const uint8_t* d = (const uint8_t*)data;
        if (size < 128 + 769 || d[0] != 10 || d[3] != 8 || d[65] != 1) return false;
        int xmin = d[4] | (d[5] << 8), ymin = d[6] | (d[7] << 8);
        int xmax = d[8] | (d[9] << 8), ymax = d[10] | (d[11] << 8);
        int bpl = d[66] | (d[67] << 8);
        pic.w = xmax - xmin + 1;
        pic.h = ymax - ymin + 1;
        if (pic.w <= 0 || pic.h <= 0 || bpl < pic.w) return false;
        const uint8_t* pal = d + size - 768;
        if (d[size - 769] != 12) return false;
        std::vector<uint8_t> idx((size_t)pic.w * pic.h);
        size_t pos = 128;
        for (int y = 0; y < pic.h; ++y)
        {
            int x = 0;
            while (x < bpl && pos < size - 769)
            {
                uint8_t b = d[pos++];
                int count = 1;
                if (b >= 0xC0)
                {
                    count = b & 0x3F;
                    b = d[pos++];
                }
                for (int i = 0; i < count && x < bpl; ++i, ++x)
                {
                    if (x < pic.w) idx[(size_t)y * pic.w + x] = b;
                }
            }
        }
        // The menu pictures key out their top-left colour (as the menus do).
        uint8_t key = idx[0];
        pic.px.resize(idx.size());
        for (size_t i = 0; i < idx.size(); ++i)
        {
            uint8_t v = idx[i];
            if (v == key || v == 0) { pic.px[i] = 0; continue; }
            pic.px[i] = 0xFF000000u | ((uint32_t)pal[v * 3 + 2] << 16) | ((uint32_t)pal[v * 3 + 1] << 8) | pal[v * 3];
        }
        return true;
    }

    // Row where most columns of the picture end (the letters' baseline).
    // Only the columns of the letters taken from this picture count (other
    // parts, like the volume slider next to MUZYKA:, end elsewhere).
    int FindBaseline(const Pic& p, int src);

    int FindBaselineAll(const Pic& p, const std::vector<std::pair<int, int>>& ranges)
    {
        std::map<int, int> votes;
        for (auto& r : ranges)
        for (int x = std::max(0, r.first); x <= std::min(p.w - 1, r.second); ++x)
        {
            for (int y = p.h - 1; y >= 0; --y)
            {
                if (p.Opaque(x, y)) { votes[y]++; break; }
            }
        }
        int best = p.h - 1, n = -1;
        for (auto& v : votes) if (v.second > n) { n = v.second; best = v.first; }
        return best;
    }

    int FindBaseline(const Pic& p, int src)
    {
        std::vector<std::pair<int, int>> ranges;
        // English pictures: the letter we take is often the first one, with
        // the hotkey underline under it; the whole picture outvotes it.
        if (g_English) return FindBaselineAll(p, { { 0, p.w - 1 } });
        for (int gi = 0; gi < kGlyphCount; ++gi)
        {
            const GlyphRef& r = kGlyphs[gi];
            if (r.src == src && r.code != 'J' && r.code != 0x0118) ranges.push_back({ r.x0, r.x1 });
        }
        if (ranges.empty()) ranges.push_back({ 0, p.w - 1 });
        return FindBaselineAll(p, ranges);
    }

    Glyph Cut(const Pic& p, int x0, int x1, bool keepBelow)
    {
        Glyph g;
        x0 = std::max(0, x0);
        x1 = std::min(p.w - 1, x1);
        g.w = x1 - x0 + 1;
        const int H = kAbove + kBelow;
        g.px.assign((size_t)g.w * H, 0);
        for (int gy = 0; gy < H; ++gy)
        {
            int y = p.baseline - kAbove + gy;
            if (y < 0 || y >= p.h) continue;
            if (!keepBelow && y > p.baseline) continue;
            for (int x = x0; x <= x1; ++x) g.px[(size_t)gy * g.w + (x - x0)] = p.px[(size_t)y * p.w + x];
        }
        return g;
    }

    // Rows of a glyph that hold pixels, split into parts by empty rows.
    std::vector<std::pair<int, int>> RowParts(const Glyph& g)
    {
        const int H = kAbove + kBelow;
        std::vector<std::pair<int, int>> parts;
        int start = -1;
        for (int y = 0; y <= H; ++y)
        {
            bool any = false;
            if (y < H)
                for (int x = 0; x < g.w && !any; ++x) any = (g.px[(size_t)y * g.w + x] >> 24) != 0;
            if (any && start < 0) start = y;
            if (!any && start >= 0) { parts.push_back({ start, y - 1 }); start = -1; }
        }
        return parts;
    }

    Glyph Rows(const Glyph& g, int y0, int y1)
    {
        Glyph out = g;
        const int H = kAbove + kBelow;
        for (int y = 0; y < H; ++y)
            if (y < y0 || y > y1)
                for (int x = 0; x < g.w; ++x) out.px[(size_t)y * g.w + x] = 0;
        return out;
    }

    // Paints `mark` over `base` with its left edge at column x, moved by dy rows.
    Glyph Combine(const Glyph& base, const Glyph& mark, int x0, int dy)
    {
        Glyph out = base;
        const int H = kAbove + kBelow;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < mark.w; ++x)
            {
                uint32_t c = mark.px[(size_t)y * mark.w + x];
                int tx = x + x0, ty = y + dy;
                if ((c >> 24) == 0 || tx < 0 || tx >= out.w || ty < 0 || ty >= H) continue;
                out.px[(size_t)ty * out.w + tx] = c;
            }
        return out;
    }

    int g_LastCropX = 0;    // left column the last Crop() removed

    // Only the columns that hold pixels (rows unchanged).
    Glyph Crop(const Glyph& g)
    {
        const int H = kAbove + kBelow;
        int x0 = g.w, x1 = -1;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < g.w; ++x)
                if (g.px[(size_t)y * g.w + x] >> 24) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
        Glyph out;
        g_LastCropX = x0;
        if (x1 < x0) return out;
        out.w = x1 - x0 + 1;
        out.px.assign((size_t)out.w * H, 0);
        for (int y = 0; y < H; ++y)
            for (int x = x0; x <= x1; ++x) out.px[(size_t)y * out.w + x - x0] = g.px[(size_t)y * g.w + x];
        return out;
    }

    bool InkAt(const Glyph& g, int x, int y)
    {
        return x >= 0 && y >= 0 && x < g.w && y < kAbove + kBelow && (g.px[(size_t)y * g.w + x] >> 24) != 0;
    }

    int LeftEdge(const Glyph& g)
    {
        // first column with a long run of pixels (the stem / the bowl)
        const int H = kAbove + kBelow;
        for (int x = 0; x < g.w; ++x)
        {
            int n = 0;
            for (int y = 0; y < H; ++y) n += InkAt(g, x, y);
            if (n >= 8) return x;
        }
        return 0;
    }

    // Pixels of `marked` (rows y0..y1) that `plain`, lined up by the left
    // edge, does not have nearby: the extra mark of a Polish letter.
    Glyph DiffMark(const Glyph& marked, const Glyph& plain, int y0, int y1)
    {
        Glyph out = marked;
        const int H = kAbove + kBelow;
        int dx = LeftEdge(plain) - LeftEdge(marked);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < marked.w; ++x)
            {
                bool keep = y >= y0 && y <= y1 && InkAt(marked, x, y);
                if (keep)
                {
                    for (int oy = -1; oy <= 1 && keep; ++oy)
                        for (int ox = -1; ox <= 1 && keep; ++ox)
                            if (InkAt(plain, x + dx + ox, y + oy)) keep = false;
                }
                if (!keep) out.px[(size_t)y * marked.w + x] = 0;
            }
        // drop stray single pixels
        Glyph clean = out;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < out.w; ++x)
            {
                if (!InkAt(out, x, y)) continue;
                int n = 0;
                for (int oy = -1; oy <= 1; ++oy)
                    for (int ox = -1; ox <= 1; ++ox)
                        if ((ox || oy) && InkAt(out, x + ox, y + oy)) n++;
                if (n < 2) clean.px[(size_t)y * out.w + x] = 0;
            }
        return clean;
    }

    // A smaller copy (percent) of a cropped mark whose pixels are in rows
    // y0..y1; the bottom row stays where it was.
    Glyph Shrink(const Glyph& g, int y0, int y1, int percent)
    {
        const int H = kAbove + kBelow;
        int sh = y1 - y0 + 1;
        int nw = std::max(1, (g.w * percent + 50) / 100), nh = std::max(1, (sh * percent + 50) / 100);
        Glyph out;
        out.w = nw;
        out.px.assign((size_t)nw * H, 0);
        for (int ny = 0; ny < nh; ++ny)
            for (int nx = 0; nx < nw; ++nx)
            {
                // average of the source pixels this one covers
                int sx0 = nx * g.w / nw, sx1 = std::max(sx0 + 1, (nx + 1) * g.w / nw);
                int sy0 = ny * sh / nh, sy1 = std::max(sy0 + 1, (ny + 1) * sh / nh);
                uint32_t r = 0, gg = 0, b = 0, a = 0, n = 0;
                for (int sy = sy0; sy < sy1; ++sy)
                    for (int sx = sx0; sx < sx1; ++sx)
                    {
                        uint32_t c = g.px[(size_t)(y0 + sy) * g.w + sx];
                        uint32_t ca = c >> 24;
                        r += (c & 0xFF) * ca; gg += ((c >> 8) & 0xFF) * ca; b += ((c >> 16) & 0xFF) * ca;
                        a += ca; n++;
                    }
                if (a == 0) continue;
                uint32_t oa = a / n;
                out.px[(size_t)(y1 - nh + 1 + ny) * nw + nx] =
                    (oa << 24) | ((b / a) << 16) | ((gg / a) << 8) | (r / a);
            }
        return out;
    }

    // Columns of the main vertical stroke: those nearly as tall as the
    // tallest column (arms next to the stem are much shorter).
    std::pair<int, int> StemRange(const Glyph& g)
    {
        const int H = kAbove + kBelow;
        std::vector<int> n(g.w, 0);
        int best = 0;
        for (int x = 0; x < g.w; ++x)
        {
            for (int y = 0; y < H; ++y) n[x] += InkAt(g, x, y);
            best = std::max(best, n[x]);
        }
        int s0 = 0;
        while (s0 < g.w - 1 && n[s0] * 100 < best * 75) s0++;
        int s1 = s0;
        while (s1 + 1 < g.w && n[s1 + 1] * 100 >= best * 75) s1++;
        return { s0, s1 };
    }

    // Removes specks: groups of up to `maxPixels` touching pixels (bits of
    // the neighbouring letters or shadows caught at the edge of a cut).
    void RemoveSpecks(Glyph& g, int maxPixels)
    {
        const int H = kAbove + kBelow;
        std::vector<int> seen((size_t)g.w * H, 0);
        for (int y0 = 0; y0 < H; ++y0)
            for (int x0 = 0; x0 < g.w; ++x0)
            {
                if (seen[(size_t)y0 * g.w + x0] || !InkAt(g, x0, y0)) continue;
                std::vector<std::pair<int, int>> group, todo{ { x0, y0 } };
                seen[(size_t)y0 * g.w + x0] = 1;
                while (!todo.empty())
                {
                    auto p = todo.back();
                    todo.pop_back();
                    group.push_back(p);
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                        {
                            int x = p.first + dx, y = p.second + dy;
                            if (!InkAt(g, x, y) || seen[(size_t)y * g.w + x]) continue;
                            seen[(size_t)y * g.w + x] = 1;
                            todo.push_back({ x, y });
                        }
                }
                if ((int)group.size() <= maxPixels)
                    for (auto& p : group) g.px[(size_t)p.second * g.w + p.first] = 0;
            }
    }

    bool Has(uint32_t code)
    {
        auto it = g_Glyphs.find(code);
        return it != g_Glyphs.end() && it->second.w > 0;
    }

    // Another release's data (GameFont: letters the release in use lacks,
    // see Harvest()): pictures are read from it instead of the game's
    IResourceFile* g_pAltFile = nullptr;

    bool ReadPic(const std::string& path, Pic& pic)
    {
        if (g_pAltFile)
        {
            Resource r(path);
            const int32 size = g_pAltFile->VGetRawResourceSize(&r);
            if (size <= 0) return false;
            std::vector<char> buf((size_t)size);
            if (g_pAltFile->VGetRawResource(&r, buf.data()) != size) return false;
            return DecodePcx(buf.data(), (size_t)size, pic);
        }
        if (!g_pApp || !g_pApp->GetResourceMgr()) return false;
        Resource res(path);
        shared_ptr<ResourceHandle> h = g_pApp->GetResourceMgr()->VGetHandle(&res);
        return h && h->GetDataBuffer() && DecodePcx(h->GetDataBuffer(), h->GetSize(), pic);
    }

    int TopRow(const Glyph& g)
    {
        auto parts = RowParts(g);
        return parts.empty() ? kAbove : parts.front().first;
    }

    // Letters of the release in use cut from its pictures (the others were
    // put together from them, and a real one of another release is better)
    std::map<uint32_t, int> g_CutCodes;

    // the letters of the other releases the player has (after Build())
    void Harvest(const std::string& mainCode);
    std::string DrawFontPath();

    // code: the release (its tables of letters); harvest: only the letters
    // cut from its pictures (another release's, for Harvest())
    void Build(const std::string& code, bool harvest)
    {
        g_Tried = true;
        if (!g_pAltFile && (!g_pApp || !g_pApp->GetResourceMgr()))
        {
            // too early (no resources yet): try again on the next call
            LOG_WARNING("GameFont: resources not ready yet");
            g_Tried = false;
            return;
        }
        if (code == "pl")
        {
            kSources = kSourcesPl; kSourceCount = (int)(sizeof(kSourcesPl) / sizeof(kSourcesPl[0]));
            kGlyphs = kGlyphsPl; kGlyphCount = (int)(sizeof(kGlyphsPl) / sizeof(kGlyphsPl[0]));
        }
        else if (code == "en" || code == "jp" || code == "ja")
        {
            kSources = kSourcesEn; kSourceCount = (int)(sizeof(kSourcesEn) / sizeof(kSourcesEn[0]));
            kGlyphs = kGlyphsEn; kGlyphCount = (int)(sizeof(kGlyphsEn) / sizeof(kGlyphsEn[0]));
            g_English = true;
            kUnderlineSource = 9;   // the O of OPTIONS
            kUnderlineX0 = 5; kUnderlineX1 = 31;
        }
        else if (code == "de")
        {
            kSources = kSourcesDe; kSourceCount = (int)(sizeof(kSourcesDe) / sizeof(kSourcesDe[0]));
            kGlyphs = kGlyphsDe; kGlyphCount = (int)(sizeof(kGlyphsDe) / sizeof(kGlyphsDe[0]));
            g_English = true;   // touching letters, no hotkey underline
            kUnderlineSource = 3;   // (the German pictures have no underline)
            kUnderlineX0 = 121; kUnderlineX1 = 141;
        }
        else if (code == "ru")
        {
            kSources = kSourcesRu; kSourceCount = (int)(sizeof(kSourcesRu) / sizeof(kSourcesRu[0]));
            kGlyphs = kGlyphsRu; kGlyphCount = (int)(sizeof(kGlyphsRu) / sizeof(kGlyphsRu[0]));
            g_English = true;       // baseline from the whole picture
            kUnderlineSource = 0;   // (no hotkey underlines in these menus)
            kUnderlineX0 = 0; kUnderlineX1 = 1;
        }
        else if (code == "es" || code == "pt" || code == "ru-bootleg")
        {
            if (code == "es")
            {
                kSources = kSourcesEs; kSourceCount = (int)(sizeof(kSourcesEs) / sizeof(kSourcesEs[0]));
                kGlyphs = kGlyphsEs; kGlyphCount = (int)(sizeof(kGlyphsEs) / sizeof(kGlyphsEs[0]));
            }
            else if (code == "pt")
            {
                kSources = kSourcesPt; kSourceCount = (int)(sizeof(kSourcesPt) / sizeof(kSourcesPt[0]));
                kGlyphs = kGlyphsPt; kGlyphCount = (int)(sizeof(kGlyphsPt) / sizeof(kGlyphsPt[0]));
            }
            else
            {
                kSources = kSourcesRuBootleg; kSourceCount = (int)(sizeof(kSourcesRuBootleg) / sizeof(kSourcesRuBootleg[0]));
                kGlyphs = kGlyphsRuBootleg; kGlyphCount = (int)(sizeof(kGlyphsRuBootleg) / sizeof(kGlyphsRuBootleg[0]));
            }
            g_English = true;     // baseline from the whole picture
            g_MixedCase = true;
            kUnderlineSource = 0;
            kUnderlineX0 = 0; kUnderlineX1 = 0;
        }
        else
        {
            LOG_WARNING("GameFont: no menu letters for language " + code);
            return;
        }
        LOG_WARNING("GameFont: building the menu letters (" + code + ")");
        g_Pics.resize(kSourceCount);
        for (int i = 0; i < kSourceCount; ++i)
        {
            // English menus with other pictures (the Japanese release): the
            // letters from the pictures it shares with the English release
            if (kSources == kSourcesEn)
            {
                Pic pp;
                if (ReadPic(kSources[i].path, pp) && (pp.w != kSources[i].w || pp.h != kSources[i].h))
                {
                    LOG_WARNING(std::string("GameFont: English menus of another release (") + kSources[i].path + "), shared pictures only");
                    kSources = kSourcesEnShared; kSourceCount = (int)(sizeof(kSourcesEnShared) / sizeof(kSourcesEnShared[0]));
                    kGlyphs = kGlyphsEnShared; kGlyphCount = (int)(sizeof(kGlyphsEnShared) / sizeof(kGlyphsEnShared[0]));
                    kUnderlineSource = 0;   // the A of AUDIO
                    kUnderlineX0 = 4; kUnderlineX1 = 29;
                    g_Pics.assign(kSourceCount, Pic());
                    i = -1;
                    continue;
                }
            }
            if (!ReadPic(kSources[i].path, g_Pics[i]))
            {
                LOG_WARNING(std::string("GameFont: cannot read ") + kSources[i].path);
                return;
            }
            if (g_Pics[i].w != kSources[i].w || g_Pics[i].h != kSources[i].h)
            {
                LOG_WARNING(std::string("GameFont: different picture (another release of the game?): ") + kSources[i].path);
                return;
            }
            g_Pics[i].baseline = FindBaseline(g_Pics[i], i);
        }

        for (int gi = 0; gi < kGlyphCount; ++gi)
        {
            const GlyphRef& r = kGlyphs[gi];
            // J, Ę, Д, Ц, Щ go under the line; with small letters any letter may (g, j, p, у...)
            bool below = g_MixedCase || r.code == 'J' || r.code == 0x0118 || r.code == 0x0414 || r.code == 0x0426 ||
                         r.code == 0x0429;
            g_Glyphs[r.code] = Cut(g_Pics[r.src], r.x0, r.x1, below);
            if (r.code != ':') RemoveSpecks(g_Glyphs[r.code], 8);
            if (!harvest) g_CutCodes[r.code] = 1;
        }
        // Russian menus without Ш, Ъ, Ю: from their own letters. Ш: Щ above
        // the line; Ъ: the left arm of Т before Ь; Ю: Н up to the middle of
        // its bar, then О.
        if (kGlyphs == kGlyphsRu)
        {
            const int H = kAbove + kBelow;
            auto inkCols = [&](const Glyph& g, int y0, int y1, int& x0, int& x1) {
                x0 = g.w; x1 = -1;
                for (int y = y0; y <= y1; ++y)
                    for (int x = 0; x < g.w; ++x)
                        if (g.px[(size_t)y * g.w + x] >> 24) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
            };
            auto join = [&](const Glyph& a, int a0, int a1, const Glyph& b) {
                Glyph o;
                const int wa = a1 - a0 + 1;
                o.w = wa + b.w;
                o.px.assign((size_t)o.w * H, 0);
                for (int y = 0; y < H; ++y)
                {
                    for (int x = 0; x < wa; ++x) o.px[(size_t)y * o.w + x] = a.px[(size_t)y * a.w + a0 + x];
                    for (int x = 0; x < b.w; ++x)
                    {
                        const uint32_t c = b.px[(size_t)y * b.w + x];
                        if (c >> 24) o.px[(size_t)y * o.w + wa + x] = c;
                    }
                }
                return o;
            };
            if (Has(0x0429) && !Has(0x0428))
            {
                g_Glyphs[0x0428] = Rows(g_Glyphs[0x0429], 0, kAbove);
            }
            if (Has(0x0422) && Has(0x042C) && !Has(0x042A))
            {
                const Glyph& t = g_Glyphs[0x0422];
                const Glyph& soft = g_Glyphs[0x042C];
                // Т's arm: its columns left of the stem (the first ink at the middle row)
                const int mid = kAbove - 11;
                int s0 = -1;
                for (int x = 0; x < t.w; ++x)
                    if (t.px[(size_t)mid * t.w + x] >> 24) { s0 = x; break; }
                if (s0 > 2) g_Glyphs[0x042A] = join(t, 0, s0 - 1, soft);
            }
            if (Has(0x041D) && Has(0x041E) && !Has(0x042E))
            {
                const Glyph& n = g_Glyphs[0x041D];
                int x0, x1;
                inkCols(n, 0, kAbove, x0, x1);
                if (x1 > x0) g_Glyphs[0x042E] = join(n, 0, (x0 + x1) / 2, g_Glyphs[0x041E]);
            }
        }
        if (harvest && !g_MixedCase)
        {
            // another release: only the letters it really has
            for (auto it = g_Glyphs.begin(); it != g_Glyphs.end();)
                it = it->second.w > 0 ? std::next(it) : g_Glyphs.erase(it);
            g_Ok = true;
            return;
        }

        // Releases with small letters: the letters as they are. The shapes
        // put together below (L from E, J from U...) are capitals of the
        // other font; the hotkey underline is not used by these menus.
        if (g_MixedCase)
        {
            g_Underline.w = 1;
            g_Underline.px.assign(kBelow, 0);
            if (g_Glyphs.count(':'))
            {
                // '.' from the colon's lower dot
                const Glyph& colon = g_Glyphs[':'];
                auto parts = RowParts(colon);
                if (parts.size() >= 2 && !Has('.'))
                    g_Glyphs['.'] = Crop(Rows(colon, parts.back().first, parts.back().second));
            }
            for (auto it = g_Glyphs.begin(); it != g_Glyphs.end();)
                it = it->second.w > 0 ? std::next(it) : g_Glyphs.erase(it);
            g_Ok = true;
            if (!harvest) Harvest(code);
            LOG_WARNING("GameFont: menu letters of the game ready, small letters too (" + ToStr((int)g_Glyphs.size()) + ")");
            return;
        }

        // English menus have no J and Z. J: the right part of U (a stem
        // with the bowl turning left at the bottom). Z: N turned a quarter
        // round (its diagonal and two bars), squeezed to the capitals' height.
        if (!Has('J') && Has('U'))
        {
            const Glyph& u = g_Glyphs['U'];
            int from = u.w * 2 / 5;
            Glyph j;
            j.w = u.w - from;
            j.px.assign((size_t)j.w * (kAbove + kBelow), 0);
            for (int y = 0; y < kAbove + kBelow; ++y)
                for (int x = 0; x < j.w; ++x) j.px[(size_t)y * j.w + x] = u.px[(size_t)y * u.w + from + x];
            g_Glyphs['J'] = Crop(j);
        }
        if (!Has('Z') && Has('N'))
        {
            const Glyph& n = g_Glyphs['N'];
            const int H = kAbove + kBelow;
            int top = TopRow(n), capH = kAbove - top + 1;
            // N's columns become Z's rows (turned clockwise), scaled to capH
            Glyph z;
            z.w = std::max(8, capH * 9 / 10);
            z.px.assign((size_t)z.w * H, 0);
            for (int y = 0; y < capH; ++y)
                for (int x = 0; x < z.w; ++x)
                {
                    // turned clockwise: target (x, y) <- source column sx, row sy
                    int sx = y * n.w / capH;
                    int sy = top + (z.w - 1 - x) * capH / z.w;
                    z.px[(size_t)(top + y) * z.w + x] = n.px[(size_t)sy * n.w + sx];
                }
            g_Glyphs['Z'] = z;
        }

        // L: in the menus it always stands with its foot under the next letter,
        // so a cut L loses the foot. It is made from E instead: the stem and
        // the bottom arm, without the top and middle arms.
        {
            const Glyph& e = g_Glyphs['E'];
            const int H = kAbove + kBelow;
            int stemEnd = StemRange(e).second;
            int probe = std::min(e.w - 3, stemEnd + 6), foot = 0;
            for (int y = kAbove; y > 0 && InkAt(e, probe, y); --y) foot++;
            Glyph l = e;
            for (int y = 0; y < H; ++y)
                for (int x = stemEnd + 1; x < e.w; ++x)
                    if (y < kAbove - foot - 1) l.px[(size_t)y * e.w + x] = 0;
            RemoveSpecks(l, 12);
            g_Glyphs['L'] = l;
        }

        // Marks for the letters the menus do not have: what Ę has more than E
        // (the hook), what Ś has more than S (the accent), the colon's dots.
        Glyph hook = Crop(DiffMark(g_Glyphs[0x0118], g_Glyphs['E'], kAbove - 8, kAbove + kBelow - 1));
        const int hookX = g_LastCropX;
        Glyph acute = Crop(DiffMark(g_Glyphs[0x015A], g_Glyphs['S'], 0, TopRow(g_Glyphs['S']) + 1));
        LOG_WARNING("GameFont: hook " + ToStr(hook.w) + " px, accent " + ToStr(acute.w) + " px");
        if (hook.w > 0)
        {
            // Ą: the hook under the right foot of A, as far right as on Ę
            const Glyph& e = g_Glyphs[0x0118];
            int fromRight = e.w - (hookX + hook.w);
            g_Glyphs[0x0104] = Combine(g_Glyphs['A'], hook, g_Glyphs['A'].w - hook.w - std::max(0, fromRight - 1), 0);
        }
        if (acute.w > 0)
        {
            g_Glyphs[0x0106] = Combine(g_Glyphs['C'], acute, (g_Glyphs['C'].w - acute.w) / 2 + 2, 0);
            g_Glyphs[0x0143] = Combine(g_Glyphs['N'], acute, (g_Glyphs['N'].w - acute.w) / 2 + 1, 0);
        }
        const Glyph& colon = g_Glyphs[':'];
        auto colonParts = RowParts(colon);
        if (colonParts.size() >= 2)
        {
            Glyph dotTop = Crop(Rows(colon, colonParts[0].first, colonParts[0].second));
            Glyph dotLow = Crop(Rows(colon, colonParts.back().first, colonParts.back().second));
            Glyph period;
            period.w = dotLow.w + 2;
            period.px.assign((size_t)period.w * (kAbove + kBelow), 0);
            g_Glyphs['.'] = Combine(period, dotLow, 1, 0);
            // Ż: the dot moved up to just above the capitals
            int capTop = TopRow(g_Glyphs['Z']);
            int dy = (capTop - 2) - colonParts[0].second;
            Glyph dot = Shrink(dotTop, colonParts[0].first, colonParts[0].second, 70);
            g_Glyphs[0x017B] = Combine(g_Glyphs['Z'], dot, (g_Glyphs['Z'].w - dot.w) / 2, dy);
        }

        // Letters for names (credits screen) the menus do not have.
        const int H = kAbove + kBelow;
        auto inkCount = [&](const Glyph& g, int x) { int n = 0; for (int y = 0; y < H; ++y) n += InkAt(g, x, y); return n; };
        auto mirror = [&](const Glyph& g) {
            Glyph m = g;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < g.w; ++x) m.px[(size_t)y * g.w + x] = g.px[(size_t)y * g.w + (g.w - 1 - x)];
            return m;
        };
        auto blank = [&](int w) { Glyph g; g.w = w; g.px.assign((size_t)w * H, 0); return g; };
        // The letters' hard black shadow (down-right of the gold): its offset and
        // colour, measured on the I. Glyphs put together from mirrored parts (X)
        // or from other pictures (digits) get it again the same way.
        auto isDark = [](uint32_t c) {
            return (c >> 24) != 0 && ((c & 0xFF) + ((c >> 8) & 0xFF) + ((c >> 16) & 0xFF)) < 150;
        };
        int shadowDx = 0, shadowDy = 0;
        uint32_t shadowColor = 0xFF000000;
        if (Has('I'))
        {
            const Glyph& i = g_Glyphs['I'];
            const int midY = (TopRow(i) + kAbove) / 2;
            int lastGold = -1, lastAny = -1;
            for (int x = 0; x < i.w; ++x)
            {
                uint32_t c = i.px[(size_t)midY * i.w + x];
                if (!(c >> 24)) continue;
                lastAny = x;
                if (!isDark(c)) lastGold = x;
            }
            if (lastGold >= 0 && lastAny > lastGold)
            {
                shadowDx = lastAny - lastGold;
                shadowColor = i.px[(size_t)midY * i.w + lastAny];
            }
            const int midX = std::max(0, lastGold - 2);
            int lastGoldY = -1, lastAnyY = -1;
            for (int y = 0; y < H; ++y)
            {
                uint32_t c = i.px[(size_t)y * i.w + midX];
                if (!(c >> 24)) continue;
                lastAnyY = y;
                if (!isDark(c)) lastGoldY = y;
            }
            if (lastGoldY >= 0 && lastAnyY > lastGoldY) shadowDy = lastAnyY - lastGoldY;
            shadowDx = std::min(shadowDx, 6);
            shadowDy = std::min(shadowDy, 6);
            LOG_WARNING("GameFont: letter shadow " + ToStr(shadowDx) + "," + ToStr(shadowDy));
        }
        auto reshadow = [&](const Glyph& g) {
            Glyph out = blank(g.w + shadowDx);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < g.w; ++x)
                {
                    uint32_t c = g.px[(size_t)y * g.w + x];
                    if ((c >> 24) && !isDark(c)) out.px[(size_t)y * out.w + x] = c;
                }
            const int steps = std::max(shadowDx, shadowDy);
            std::vector<uint32_t> gold = out.px;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < out.w; ++x)
                {
                    if (!(gold[(size_t)y * out.w + x] >> 24)) continue;
                    for (int k = 1; k <= steps; ++k)
                    {
                        const int sx = x + std::min(k, shadowDx), sy = y + std::min(k, shadowDy);
                        if (sx >= out.w || sy >= H) break;
                        uint32_t& d = out.px[(size_t)sy * out.w + sx];
                        if (!(d >> 24)) d = shadowColor;
                    }
                }
            return out;
        };
        // A horizontal stroke of the font: the rows of T's top bar (a column
        // a third of the way in, clear of the stem and the end serifs).
        std::vector<uint32_t> bar;
        {
            const Glyph& t = g_Glyphs['T'];
            int x = t.w * 3 / 10, y = TopRow(t);
            while (y < H && !InkAt(t, x, y)) y++;
            for (; y < H && InkAt(t, x, y); ++y) bar.push_back(t.px[(size_t)y * t.w + x]);
            LOG_WARNING("GameFont: bar " + ToStr((int)bar.size()) + " rows");
        }
        const int capTop = TopRow(g_Glyphs['O']);
        const int capMid = (capTop + kAbove) / 2;

        // Ł: L with a slanted stroke across its stem, a little below the
        // middle. The stroke is as thick as the font's bars and takes the
        // stem's own colours row by row, with the letters' dark edge around it.
        if (!bar.empty() && g_Glyphs.count('L'))
        {
            Glyph l = g_Glyphs['L'];
            std::pair<int, int> stem = StemRange(l);
            const int stemMid = (stem.first + stem.second) / 2;
            const int thick = std::max(2, (int)bar.size() - 1);
            const int midY = capMid + (kAbove - capMid) / 4;
            // the edge colour: the stem's outermost ink, left of it at mid height
            uint32_t edge = 0xFF000000u;
            for (int x = 0; x <= stem.first; ++x)
                if (InkAt(l, x, midY)) { edge = l.px[(size_t)midY * l.w + x]; break; }
            const int reach = std::max(4, (stem.second - stem.first + 1) * 2 / 3 + 3);
            const int x0 = std::max(0, stem.first - reach), x1 = std::min(l.w - 1, stem.second + reach);
            Glyph out = l;
            auto put = [&](int x, int y, uint32_t c) { if (x >= 0 && x < l.w && y >= 0 && y < H) out.px[(size_t)y * l.w + x] = c; };
            for (int x = x0; x <= x1; ++x)
            {
                const int yc = midY + (int)std::lround((stemMid - x) * 0.6);
                const int y0 = yc - thick / 2;
                for (int k = 0; k < thick; ++k)
                {
                    int y = y0 + k;
                    uint32_t c = InkAt(l, stemMid, y) ? l.px[(size_t)y * l.w + stemMid] : bar[std::min(k, (int)bar.size() - 1)];
                    put(x, y, c);
                }
                // dark edge above and below, where there is no ink of the L
                if (y0 - 1 >= 0 && !InkAt(l, x, y0 - 1)) put(x, y0 - 1, edge);
                if (y0 + thick < H && !InkAt(l, x, y0 + thick)) put(x, y0 + thick, edge);
            }
            // the ends of the stroke
            for (int k = -1; k <= thick; ++k)
            {
                int yl = midY + (int)std::lround((stemMid - (x0 - 1)) * 0.6) - thick / 2 + k;
                int yr = midY + (int)std::lround((stemMid - (x1 + 1)) * 0.6) - thick / 2 + k;
                if (x0 - 1 >= 0 && !InkAt(l, x0 - 1, yl)) put(x0 - 1, yl, edge);
                if (x1 + 1 < l.w && !InkAt(l, x1 + 1, yr)) put(x1 + 1, yr, edge);
            }
            if (!Has(0x0141)) g_Glyphs[0x0141] = out;
        }
        if (!bar.empty())
        {
            // H: two I stems joined by the bar, a little above the middle.
            // the I without its side spacing; the serifs of the two stems
            // nearly touch, like in the font's own N and U
            Glyph i = Crop(g_Glyphs['I']);
            std::pair<int, int> stem = StemRange(i);
            const int gap = 3;
            Glyph h = blank(i.w * 2 + gap + 2);
            h = Combine(h, i, 1, 0);
            h = Combine(h, i, 1 + i.w + gap, 0);
            int from = 1 + stem.second + 1, to = 1 + i.w + gap + stem.first - 1;
            int top = capMid - (int)bar.size() / 2 - 1;
            for (int k = 0; k < (int)bar.size(); ++k)
                for (int x = from; x <= to; ++x) h.px[(size_t)(top + k) * h.w + x] = bar[k];
            if (!Has('H')) g_Glyphs['H'] = h;
            // Dash (–, -): the bar, short, in the middle.
            Glyph dash = blank(20);
            top = capMid - (int)bar.size() / 2;
            for (int k = 0; k < (int)bar.size(); ++k)
                for (int x = 3; x < dash.w - 3; ++x) dash.px[(size_t)(top + k) * dash.w + x] = bar[k];
            g_Glyphs[0x2013] = dash;
            g_Glyphs['-'] = dash;
        }
        if (!Has('V'))
        {
            // V: the upper part of Y (a V on a stem), stretched down to the
            // baseline; the serif rows at the top keep their size.
            const Glyph& y = g_Glyphs['Y'];
            const int top = TopRow(y);
            auto runsAt = [&](int row) {
                int runs = 0;
                bool in = false;
                for (int x = 0; x < y.w; ++x)
                {
                    bool ink = InkAt(y, x, row);
                    if (ink && !in) runs++;
                    in = ink;
                }
                return runs;
            };
            // the fork: first row (below the serifs) where the arms have met
            int fork = -1;
            for (int row = top + 4; row < kAbove; ++row)
                if (runsAt(row) == 1 && runsAt(row - 1) >= 2) { fork = row; break; }
            if (fork > top + 6)
            {
                const int keep = 4;
                Glyph v = blank(y.w);
                for (int row = top; row <= kAbove; ++row)
                {
                    int src = row;
                    if (row >= top + keep)
                        src = top + keep + (row - top - keep) * (fork - top - keep) / std::max(1, kAbove - top - keep);
                    for (int x = 0; x < y.w; ++x) v.px[(size_t)row * v.w + x] = y.px[(size_t)src * y.w + x];
                }
                g_Glyphs['V'] = v;
            }
            LOG_WARNING("GameFont: V fork at " + ToStr(fork) + ", top " + ToStr(top));
        }
        if (!Has('X') && Has('K'))
        {
            // X: the arms of the K (right of its stem: one up, one down from
            // the middle) and their mirror image side by side, so they cross.
            const Glyph& k = g_Glyphs['K'];
            std::pair<int, int> stem = StemRange(k);
            Glyph arms = blank(k.w);
            for (int row = 0; row < H; ++row)
                for (int c = stem.second + 1; c < k.w; ++c)
                    arms.px[(size_t)row * k.w + c] = k.px[(size_t)row * k.w + c];
            arms = Crop(arms);
            if (arms.w > 4)
            {
                const int overlap = 3;
                Glyph x = blank(arms.w * 2 - overlap + 2);
                x = Combine(x, mirror(arms), 1, 0);
                x = Combine(x, arms, 1 + arms.w - overlap, 0);
                g_Glyphs['X'] = shadowDx || shadowDy ? reshadow(x) : x;
            }
        }
        if (!Has('Q') && Has('O') && Has('R'))
        {
            // Q: the O with the leg of the R (its lower right part) as the
            // tail, crossing the bottom right of the bowl, a little below
            // the baseline.
            const Glyph& o = g_Glyphs['O'];
            const Glyph& r = g_Glyphs['R'];
            Glyph leg;
            {
                // only the leg: the columns right of the R's middle
                Glyph right = blank(r.w);
                for (int row = capMid + 2; row <= kAbove; ++row)
                    for (int c = r.w * 11 / 20; c < r.w; ++c)
                        right.px[(size_t)row * r.w + c] = r.px[(size_t)row * r.w + c];
                leg = Crop(right);
            }
            Glyph q = blank(o.w + leg.w / 4);
            q = Combine(q, o, 0, 0);
            q = Combine(q, leg, o.w - leg.w * 3 / 4, 5);
            g_Glyphs['Q'] = q;
        }
        if (acute.w > 0)
        {
            // Í, and a caron (Š, Č) made of the accent and its mirror image.
            g_Glyphs[0x00CD] = Combine(g_Glyphs['I'], acute, (g_Glyphs['I'].w - acute.w) / 2 + 1, 0);
            Glyph caron = blank(acute.w * 2 - 2);
            caron = Combine(caron, mirror(acute), 0, 0);
            caron = Combine(caron, acute, acute.w - 2, 0);
            int top = TopRow(acute), bottom = top;
            auto parts = RowParts(acute);
            if (!parts.empty()) bottom = parts.back().second;
            caron = Crop(Shrink(caron, top, bottom, 75));
            g_Glyphs[0x0160] = Combine(g_Glyphs['S'], caron, (g_Glyphs['S'].w - caron.w) / 2, 0);
            g_Glyphs[0x010C] = Combine(g_Glyphs['C'], caron, (g_Glyphs['C'].w - caron.w) / 2 + 1, 0);
        }
        if (colonParts.size() >= 2)
        {
            Glyph dotTop = Crop(Rows(colon, colonParts[0].first, colonParts[0].second));
            Glyph dot = Shrink(dotTop, colonParts[0].first, colonParts[0].second, 65);
            int dy = (capTop - 2) - colonParts[0].second;
            // Ö: two dots over O
            Glyph o = g_Glyphs['O'];
            int mid = o.w / 2;
            o = Combine(o, dot, mid - dot.w - 2, dy);
            o = Combine(o, dot, mid + 2, dy);
            g_Glyphs[0x00D6] = o;
            // Ä, Ü: the same dots over A and U (German texts of the port;
            // the German release has its own Ü)
            if (Has('A') && !Has(0x00C4))
            {
                Glyph a = g_Glyphs['A'];
                int am = a.w / 2;
                a = Combine(a, dot, am - dot.w - 2, dy);
                g_Glyphs[0x00C4] = Combine(a, dot, am + 2, dy);
            }
            if (Has('U') && !Has(0x00DC))
            {
                Glyph u = g_Glyphs['U'];
                int um = u.w / 2;
                u = Combine(u, dot, um - dot.w - 2, dy);
                g_Glyphs[0x00DC] = Combine(u, dot, um + 2, dy);
            }
            // middle dot (between names): the colon's top dot at half height
            Glyph mdot = blank(dotTop.w + 8);
            int ddy = capMid - (colonParts[0].first + colonParts[0].second) / 2;
            g_Glyphs[0x00B7] = Combine(mdot, dotTop, 4, ddy);
        }

        // Slashes (folder paths): the I, slanted (each row moved sideways);
        // zero: the O (the menu letters have no digits).
        if (Has('I'))
        {
            Glyph i = Crop(g_Glyphs['I']);
            const int top = TopRow(i), bottom = kAbove;
            const int lean = std::max(1, (bottom - top) * 2 / 5);
            for (int back = 0; back < 2; ++back)
            {
                Glyph g = blank(i.w + lean + 2);
                for (int y = 0; y < H; ++y)
                {
                    int t = std::min(std::max(y - top, 0), bottom - top);
                    int dx = back ? t * lean / std::max(1, bottom - top) : (bottom - top - t) * lean / std::max(1, bottom - top);
                    for (int x = 0; x < i.w; ++x) g.px[(size_t)y * g.w + x + dx + 1] = i.px[(size_t)y * i.w + x];
                }
                g_Glyphs[back ? '\\' : '/'] = g;
            }
        }
        // Digits: the menu letters have none, but the New Game list's level pictures
        // start with them in the same lettering, a little smaller ("1- LA ROCA" ...
        // "9-PIRATES COVE", "10-CLIFFS"): the first part of LEVELONE..LEVELNINE (columns
        // with pixels, up to the first empty one), the second part of LEVELTEN = 0.
        // Grown to the height of the capitals and put on their baseline (custom level
        // names like "Claw - Level 14" were drawn in another font for the digits).
        if (Has('O'))
        {
            static const char* kLevelPics[] = {
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/001_LEVELONE.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/004_LEVELTWO.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/007_LEVELTHREE.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/010_LEVELFOUR.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/013_LEVELFIVE.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/016_LEVELSIX.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/019_LEVELSEVEN.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/022_LEVELEIGHT.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/025_LEVELNINE.PCX",
                "/STATES/MENU/IMAGES/MAIN/SINGLEPLAYER/LEVELS/028_LEVELTEN.PCX",
            };
            const int capTopD = TopRow(g_Glyphs['O']);
            const int capH = kAbove - capTopD;          // rows of a capital above the baseline
            int made = 0;
            for (int d = 1; d <= 10; ++d)
            {
                const uint32_t code = d == 10 ? '0' : (uint32_t)('0' + d);
                Pic pic;
                if (!ReadPic(kLevelPics[d - 1], pic)) continue;
                // parts: runs of columns with lit pixels (the black-ish edging joins them)
                auto lit = [&](int x, int y) {
                    const uint32_t c = pic.px[(size_t)y * pic.w + x];
                    return (c >> 24) != 0 && ((c & 0xFF) + ((c >> 8) & 0xFF) + ((c >> 16) & 0xFF)) > 0;
                };
                std::vector<std::pair<int, int>> parts;
                int start = -1;
                for (int x = 0; x <= pic.w; ++x)
                {
                    bool any = false;
                    if (x < pic.w) for (int y = 0; y < pic.h && !any; ++y) any = lit(x, y);
                    if (any && start < 0) start = x;
                    if (!any && start >= 0) { parts.push_back({ start, x - 1 }); start = -1; }
                }
                const size_t want = d == 10 ? 1 : 0;
                if (parts.size() <= want) continue;
                const int x0 = parts[want].first, x1 = parts[want].second;
                int top = pic.h, bottom = -1;
                for (int y = 0; y < pic.h; ++y)
                    for (int x = x0; x <= x1; ++x)
                        if (lit(x, y)) { top = std::min(top, y); bottom = std::max(bottom, y); }
                if (bottom < top || x1 - x0 > 40 || bottom - top < 6) continue;   // not a digit
                const int srcH = bottom - top + 1, srcW = x1 - x0 + 1;
                const int dstH = std::max(srcH, capH);
                const int dstW = std::max(1, (int)std::lround((double)srcW * dstH / srcH));
                Glyph g = blank(dstW + 2);
                for (int y = 0; y < dstH; ++y)
                    for (int x = 0; x < dstW; ++x)
                    {
                        const int sx = x0 + x * srcW / dstW, sy = top + y * srcH / dstH;
                        const int gy = kAbove - dstH + 1 + y;
                        if (gy < 0 || gy >= H || !lit(sx, sy)) continue;
                        g.px[(size_t)gy * g.w + x + 1] = pic.px[(size_t)sy * pic.w + sx];
                    }
                g_Glyphs[code] = shadowDx || shadowDy ? reshadow(g) : g;
                if (!harvest) g_CutCodes[code] = 1;
                ++made;
            }
            // the level list's digits are lighter than the menu letters: their gold
            // brought to the letters' (average colour of the O's gold)
            if (made)
            {
                auto goldMean = [&](const Glyph& g, double m[3]) {
                    double n = 0; m[0] = m[1] = m[2] = 0;
                    for (uint32_t c : g.px)
                        if ((c >> 24) && !isDark(c))
                        {
                            for (int k = 0; k < 3; ++k) m[k] += (c >> (8 * k)) & 0xFF;
                            n += 1;
                        }
                    if (n > 0) for (int k = 0; k < 3; ++k) m[k] /= n;
                    return n > 0;
                };
                double letters[3], digits[3] = { 0, 0, 0 }, one[3];
                int counted = 0;
                for (char d = '0'; d <= '9'; ++d)
                    if (g_Glyphs.count((uint32_t)d) && goldMean(g_Glyphs[(uint32_t)d], one))
                    {
                        for (int k = 0; k < 3; ++k) digits[k] += one[k];
                        ++counted;
                    }
                if (counted && goldMean(g_Glyphs['O'], letters))
                {
                    double f[3];
                    for (int k = 0; k < 3; ++k) f[k] = digits[k] > 0 ? letters[k] * counted / digits[k] : 1.0;
                    for (char d = '0'; d <= '9'; ++d)
                    {
                        if (!g_Glyphs.count((uint32_t)d)) continue;
                        for (uint32_t& c : g_Glyphs[(uint32_t)d].px)
                        {
                            if (!(c >> 24) || isDark(c)) continue;
                            uint32_t out = c & 0xFF000000;
                            for (int k = 0; k < 3; ++k)
                                out |= (uint32_t)std::min(255.0, ((c >> (8 * k)) & 0xFF) * f[k]) << (8 * k);
                            c = out;
                        }
                    }
                }
            }
            if (made) LOG_WARNING("GameFont: digits from the level list (" + ToStr(made) + ")");
        }
        if (Has('O') && !Has('0')) g_Glyphs['0'] = g_Glyphs['O'];

        // Underline: one column from the middle of the original one.
        const Pic& u = g_Pics[kUnderlineSource];
        g_Underline.w = 1;
        g_Underline.px.assign(kBelow, 0);
        int ux = (kUnderlineX0 + kUnderlineX1) / 2;
        for (int y = 1; y < kBelow; ++y)
        {
            int py = u.baseline + y;
            if (py < u.h) g_Underline.px[y] = u.px[(size_t)py * u.w + ux];
        }

        int underlineRows = 0;
        for (uint32_t c : g_Underline.px) underlineRows += (c >> 24) != 0;
        if (underlineRows == 0 && !bar.empty())
        {
            for (int k = 0; k < (int)bar.size() && 2 + k < kBelow; ++k) g_Underline.px[2 + k] = bar[k];
            underlineRows = -(int)bar.size();
        }
        LOG_WARNING("GameFont: underline " + ToStr(underlineRows) + " rows (negative: made from the bar)");

        // drop letters that could not be made (empty)
        for (auto it = g_Glyphs.begin(); it != g_Glyphs.end();)
            it = it->second.w > 0 ? std::next(it) : g_Glyphs.erase(it);

        g_Ok = true;
        if (!harvest) Harvest(code);
        LOG_WARNING("GameFont: menu letters of the game ready (" + ToStr((int)g_Glyphs.size()) + ")");
    }

    // The letter without its mark, for releases whose menus lack the marked one.
    uint32_t BaseLetter(uint32_t cp)
    {
        switch (cp)
        {
            case 0x0104: return 'A';
            case 0x0106: case 0x010C: return 'C';
            case 0x0118: return 'E';
            case 0x00CD: return 'I';
            case 0x0141: return 'L';
            case 0x0143: return 'N';
            case 0x00D3: case 0x00D6: return 'O';
            case 0x015A: case 0x0160: return 'S';
            case 0x0179: case 0x017B: return 'Z';
            // Spanish / Portuguese marks (small letters keep their case)
            case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3: case 0x00E4: return 'a';
            case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: case 0x00C4: return 'A';
            case 0x00E7: return 'c';
            case 0x00C7: return 'C';
            case 0x00E8: case 0x00E9: case 0x00EA: return 'e';
            case 0x00C8: case 0x00C9: case 0x00CA: return 'E';
            case 0x00EC: case 0x00ED: case 0x00EE: return 'i';
            case 0x00F1: return 'n';
            case 0x00D1: return 'N';
            case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5: case 0x00F6: return 'o';
            case 0x00D2: case 0x00D4: case 0x00D5: return 'O';
            case 0x00F9: case 0x00FA: case 0x00FB: case 0x00FC: return 'u';
            case 0x00D9: case 0x00DA: case 0x00DB: case 0x00DC: return 'U';
            case 0x0451: return 0x0435;   // ё -> е
            case 0x0401: return 0x0415;   // Ё -> Е
            default: return cp;
        }
    }

    // The same letter in the other case (Latin, Latin-1, Cyrillic); 0: none.
    uint32_t OtherCase(uint32_t cp)
    {
        if (cp >= 'a' && cp <= 'z') return cp - 32;
        if (cp >= 'A' && cp <= 'Z') return cp + 32;
        if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;
        if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 32;
        if (cp >= 0x0430 && cp <= 0x044F) return cp - 32;
        if (cp >= 0x0410 && cp <= 0x042F) return cp + 32;
        if (cp >= 0x0450 && cp <= 0x045F) return cp - 80;
        if (cp >= 0x0400 && cp <= 0x040F) return cp + 80;
        return 0;
    }

    uint32_t Upper(uint32_t cp);

    std::vector<uint32_t> Decode(const std::string& s)
    {
        std::vector<uint32_t> out;
        for (size_t i = 0; i < s.size();)
        {
            uint8_t c = (uint8_t)s[i];
            uint32_t cp;
            int n;
            if (c < 0x80) { cp = c; n = 1; }
            else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; }
            else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
            else { cp = c & 0x07; n = 4; }
            for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | ((uint8_t)s[i + k] & 0x3F);
            i += n;
            if (g_MixedCase)
            {
                // the case stays (FindGlyph falls back to the other one)
                out.push_back(cp);
                continue;
            }
            // upper case (the menus of this release have capitals only)
            cp = Upper(cp);
            out.push_back(cp);
        }
        return out;
    }

    // ------------------------------------------------------ the whole font
    // The menus of a release have only the letters of its own texts. The
    // rest (other languages' letters, accents, digits, punctuation) comes,
    // the first time a text needs it, from:
    //   1. another release in data/<code>/ that has the letter (the same
    //      lettering, cut the same way - Harvest()),
    //   2. the letter without its mark (from the game) with the mark drawn
    //      on it (Ą = A + ogonek, Ü = U + two dots, Й = И + breve),
    //   3. menufont.ttf (EB Garamond) shaded and coloured like the game's
    //      letters: gold, lit from the top left, the right and lower edge
    //      darker, a dark shadow to the lower right (Style, DrawStyled()).
    // Nothing of the game's pictures ships with ReClaw: all of it is made
    // from the player's own data, each start.
    // (scripts: generated with Python's unicodedata - the letter without its mark)
    const uint16_t kDecomp[][2] = {
        { 0x00C0, 0x0041 }, { 0x00C1, 0x0041 }, { 0x00C2, 0x0041 }, { 0x00C3, 0x0041 }, { 0x00C4, 0x0041 },
        { 0x00C5, 0x0041 }, { 0x00C7, 0x0043 }, { 0x00C8, 0x0045 }, { 0x00C9, 0x0045 }, { 0x00CA, 0x0045 },
        { 0x00CB, 0x0045 }, { 0x00CC, 0x0049 }, { 0x00CD, 0x0049 }, { 0x00CE, 0x0049 }, { 0x00CF, 0x0049 },
        { 0x00D1, 0x004E }, { 0x00D2, 0x004F }, { 0x00D3, 0x004F }, { 0x00D4, 0x004F }, { 0x00D5, 0x004F },
        { 0x00D6, 0x004F }, { 0x00D8, 0x004F }, { 0x00D9, 0x0055 }, { 0x00DA, 0x0055 }, { 0x00DB, 0x0055 },
        { 0x00DC, 0x0055 }, { 0x00DD, 0x0059 }, { 0x00E0, 0x0061 }, { 0x00E1, 0x0061 }, { 0x00E2, 0x0061 },
        { 0x00E3, 0x0061 }, { 0x00E4, 0x0061 }, { 0x00E5, 0x0061 }, { 0x00E7, 0x0063 }, { 0x00E8, 0x0065 },
        { 0x00E9, 0x0065 }, { 0x00EA, 0x0065 }, { 0x00EB, 0x0065 }, { 0x00EC, 0x0069 }, { 0x00ED, 0x0069 },
        { 0x00EE, 0x0069 }, { 0x00EF, 0x0069 }, { 0x00F1, 0x006E }, { 0x00F2, 0x006F }, { 0x00F3, 0x006F },
        { 0x00F4, 0x006F }, { 0x00F5, 0x006F }, { 0x00F6, 0x006F }, { 0x00F8, 0x006F }, { 0x00F9, 0x0075 },
        { 0x00FA, 0x0075 }, { 0x00FB, 0x0075 }, { 0x00FC, 0x0075 }, { 0x00FD, 0x0079 }, { 0x00FF, 0x0079 },
        { 0x0100, 0x0041 }, { 0x0101, 0x0061 }, { 0x0102, 0x0041 }, { 0x0103, 0x0061 }, { 0x0104, 0x0041 },
        { 0x0105, 0x0061 }, { 0x0106, 0x0043 }, { 0x0107, 0x0063 }, { 0x0108, 0x0043 }, { 0x0109, 0x0063 },
        { 0x010A, 0x0043 }, { 0x010B, 0x0063 }, { 0x010C, 0x0043 }, { 0x010D, 0x0063 }, { 0x010E, 0x0044 },
        { 0x010F, 0x0064 }, { 0x0110, 0x0044 }, { 0x0111, 0x0064 }, { 0x0112, 0x0045 }, { 0x0113, 0x0065 },
        { 0x0114, 0x0045 }, { 0x0115, 0x0065 }, { 0x0116, 0x0045 }, { 0x0117, 0x0065 }, { 0x0118, 0x0045 },
        { 0x0119, 0x0065 }, { 0x011A, 0x0045 }, { 0x011B, 0x0065 }, { 0x011C, 0x0047 }, { 0x011D, 0x0067 },
        { 0x011E, 0x0047 }, { 0x011F, 0x0067 }, { 0x0120, 0x0047 }, { 0x0121, 0x0067 }, { 0x0122, 0x0047 },
        { 0x0123, 0x0067 }, { 0x0124, 0x0048 }, { 0x0125, 0x0068 }, { 0x0126, 0x0048 }, { 0x0127, 0x0068 },
        { 0x0128, 0x0049 }, { 0x0129, 0x0069 }, { 0x012A, 0x0049 }, { 0x012B, 0x0069 }, { 0x012C, 0x0049 },
        { 0x012D, 0x0069 }, { 0x012E, 0x0049 }, { 0x012F, 0x0069 }, { 0x0130, 0x0049 }, { 0x0134, 0x004A },
        { 0x0135, 0x006A }, { 0x0136, 0x004B }, { 0x0137, 0x006B }, { 0x0139, 0x004C }, { 0x013A, 0x006C },
        { 0x013B, 0x004C }, { 0x013C, 0x006C }, { 0x013D, 0x004C }, { 0x013E, 0x006C }, { 0x013F, 0x004C },
        { 0x0140, 0x006C }, { 0x0141, 0x004C }, { 0x0142, 0x006C }, { 0x0143, 0x004E }, { 0x0144, 0x006E },
        { 0x0145, 0x004E }, { 0x0146, 0x006E }, { 0x0147, 0x004E }, { 0x0148, 0x006E }, { 0x014C, 0x004F },
        { 0x014D, 0x006F }, { 0x014E, 0x004F }, { 0x014F, 0x006F }, { 0x0150, 0x004F }, { 0x0151, 0x006F },
        { 0x0154, 0x0052 }, { 0x0155, 0x0072 }, { 0x0156, 0x0052 }, { 0x0157, 0x0072 }, { 0x0158, 0x0052 },
        { 0x0159, 0x0072 }, { 0x015A, 0x0053 }, { 0x015B, 0x0073 }, { 0x015C, 0x0053 }, { 0x015D, 0x0073 },
        { 0x015E, 0x0053 }, { 0x015F, 0x0073 }, { 0x0160, 0x0053 }, { 0x0161, 0x0073 }, { 0x0162, 0x0054 },
        { 0x0163, 0x0074 }, { 0x0164, 0x0054 }, { 0x0165, 0x0074 }, { 0x0166, 0x0054 }, { 0x0167, 0x0074 },
        { 0x0168, 0x0055 }, { 0x0169, 0x0075 }, { 0x016A, 0x0055 }, { 0x016B, 0x0075 }, { 0x016C, 0x0055 },
        { 0x016D, 0x0075 }, { 0x016E, 0x0055 }, { 0x016F, 0x0075 }, { 0x0170, 0x0055 }, { 0x0171, 0x0075 },
        { 0x0172, 0x0055 }, { 0x0173, 0x0075 }, { 0x0174, 0x0057 }, { 0x0175, 0x0077 }, { 0x0176, 0x0059 },
        { 0x0177, 0x0079 }, { 0x0178, 0x0059 }, { 0x0179, 0x005A }, { 0x017A, 0x007A }, { 0x017B, 0x005A },
        { 0x017C, 0x007A }, { 0x017D, 0x005A }, { 0x017E, 0x007A }, { 0x0400, 0x0415 }, { 0x0401, 0x0415 },
        { 0x0403, 0x0413 }, { 0x0407, 0x0406 }, { 0x040C, 0x041A }, { 0x040D, 0x0418 }, { 0x040E, 0x0423 },
        { 0x0419, 0x0418 }, { 0x0439, 0x0438 }, { 0x0450, 0x0435 }, { 0x0451, 0x0435 }, { 0x0453, 0x0433 },
        { 0x0457, 0x0456 }, { 0x045C, 0x043A }, { 0x045D, 0x0438 }, { 0x045E, 0x0443 },
    };

    uint32_t DecompBase(uint32_t cp)
    {
        for (const auto& d : kDecomp) if (d[0] == cp) return d[1];
        return 0;
    }

    const Glyph* FindGlyph(uint32_t cp);

    // Letters of the other releases the player has (data/<code>/).
    std::map<uint32_t, Glyph> g_Harvest;
    bool g_HarvestDone = false;

    // Rows from the top of a capital to the baseline (0: no capital).
    int CapHeightOf(const std::map<uint32_t, Glyph>& m)
    {
        for (uint32_t c : std::initializer_list<uint32_t>{ (uint32_t)'O', (uint32_t)'H', (uint32_t)'N', (uint32_t)'E', (uint32_t)'C', 0x041Eu, 0x041Du })
        {
            auto it = m.find(c);
            if (it != m.end() && it->second.w > 0) return kAbove - TopRow(it->second) + 1;
        }
        return 0;
    }

    // Scaled about the baseline (num/den), nearest pixel.
    Glyph ScaleGlyph(const Glyph& g, int num, int den)
    {
        const int H = kAbove + kBelow;
        Glyph out;
        out.w = std::max(1, (g.w * num + den / 2) / den);
        out.px.assign((size_t)out.w * H, 0);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < out.w; ++x)
            {
                const int sy = kAbove + (int)std::floor((y - kAbove) * (double)den / num + 0.5);
                const int sx = std::min(g.w - 1, x * den / num);
                if (sy >= 0 && sy < H) out.px[(size_t)y * out.w + x] = g.px[(size_t)sy * g.w + sx];
            }
        return out;
    }

    // --menu-font (ExportFromData): the release and the other ones given there
    std::string g_CliCode;
    std::vector<std::pair<std::string, std::string>> g_CliOthers;

    IResourceFile* OpenData(const std::string& path)
    {
        IResourceFile* file = ResourceDirectory::LooksLikeAssetsFolder(path) ? (IResourceFile*)new ResourceDirectory(path)
                                                                             : (IResourceFile*)new ResourceRezArchive(path);
        if (file->VOpen()) return file;
        delete file;
        return nullptr;
    }

    // Releases drawn in the same lettering (their menu pictures side by
    // side): the Polish menus (a light Roman, all capitals); the English,
    // Japanese, Spanish and Portuguese ones (a heavy Roman - English only in
    // capitals); the German and Russian bootleg ones (a plain serif in
    // flat yellow); the Russian one (Russobit-M: Cyrillic capitals of its
    // own). Letters are only taken from a release of the same lettering.
    int Family(const std::string& code)
    {
        if (code == "pl") return 1;
        if (code == "de" || code == "ru-bootleg") return 3;
        if (code == "ru") return 4;
        return 2;
    }

    void Harvest(const std::string& mainCode)
    {
        g_HarvestDone = true;
        std::vector<std::pair<std::string, std::string>> others = g_CliOthers;
        if (g_CliCode.empty())
        {
            if (!g_pApp || !g_pApp->GetGameConfig()) return;
            for (const GameLanguages::Entry& e : GameLanguages::Available())
                if (!e.data.empty()) others.push_back({ e.code, g_pApp->GetGameConfig()->assetsFolder + e.data });
        }
        IResourceFile* const mainFile = g_pAltFile;
        // the state of the release in use, back after the others
        std::map<uint32_t, Glyph> glyphs;
        glyphs.swap(g_Glyphs);
        std::vector<Pic> pics;
        pics.swap(g_Pics);
        const Glyph underline = g_Underline;
        const bool english = g_English, mixed = g_MixedCase, ok = g_Ok, tried = g_Tried;
        const Source* sources = kSources; const int sourceCount = kSourceCount;
        const GlyphRef* refs = kGlyphs; const int refCount = kGlyphCount;
        const int uSrc = kUnderlineSource, uX0 = kUnderlineX0, uX1 = kUnderlineX1;
        const int capMain = CapHeightOf(glyphs);

        for (const auto& other : others)
        {
            const std::string& code = other.first;
            const std::string& path = other.second;
            if (code == mainCode || Family(code) != Family(mainCode)) continue;
            std::unique_ptr<IResourceFile> file(OpenData(path));
            if (!file) continue;
            g_pAltFile = file.get();
            g_Glyphs.clear();
            g_Pics.clear();
            g_English = g_MixedCase = g_Ok = false;
            Build(code, true);
            g_pAltFile = mainFile;
            if (!g_Ok) continue;
            const int cap = CapHeightOf(g_Glyphs);
            // letters of another size lose their shape when scaled: drawn instead
            if (cap <= 0 || capMain <= 0 || std::abs(cap - capMain) > 2)
            {
                LOG_WARNING("GameFont: the " + code + " release's letters are another size (" + ToStr(cap) + " px, not " +
                            ToStr(capMain) + "): not taken");
                continue;
            }
            int n = 0;
            for (auto& kv : g_Glyphs)
            {
                const uint32_t c = kv.first;
                if (c < 'A' || g_Harvest.count(c)) continue;
                if (g_CutCodes.count(c))
                {
                    // a capital of the release in use, but shorter than the
                    // others (cut from a smaller word): the other release's one
                    const bool capital = (c >= 'A' && c <= 'Z') || (c >= 0x0410 && c <= 0x042F);
                    auto own = glyphs.find(c);
                    if (!capital || own == glyphs.end() || kAbove - TopRow(own->second) + 1 >= capMain * 9 / 10) continue;
                }
                // (L: the cut ones lose their foot under the next letter, so
                // the one made of E stays - when there is one)
                if (c == 'L' && glyphs.count('L')) continue;
                g_Harvest[c] = cap != capMain ? ScaleGlyph(kv.second, capMain, cap) : kv.second;
                ++n;
            }
            LOG_WARNING("GameFont: " + ToStr(n) + " letters from the " + code + " release (" + path + ")");
        }

        // the real letters in place of the ones put together
        for (auto& kv : g_Harvest) glyphs[kv.first] = kv.second;
        // Z turned from N (English menus) is too small next to the other
        // capitals: drawn instead (Ż then gets its dot on that one)
        if (!g_CutCodes.count('Z') && !g_Harvest.count('Z') && !DrawFontPath().empty())
        {
            glyphs.erase('Z');
            if (!g_CutCodes.count(0x017B)) glyphs.erase(0x017B);
        }
        g_Glyphs.swap(glyphs);
        g_Pics.swap(pics);
        g_Underline = underline;
        g_English = english; g_MixedCase = mixed; g_Ok = ok; g_Tried = tried;
        kSources = sources; kSourceCount = sourceCount;
        kGlyphs = refs; kGlyphCount = refCount;
        kUnderlineSource = uSrc; kUnderlineX0 = uX0; kUnderlineX1 = uX1;
    }

    // Colours of the game's letters (learnt from them: Style()).
    struct LetterStyle
    {
        bool learnt = false;
        uint32_t middle = 0xFF62DDEFu;   // (R 239, G 221, B 98)
        uint32_t lit = 0xFF68E4F6u;      // the left / top edge
        uint32_t dark = 0xFF38818Bu;     // the right / lower edge
        uint32_t shadow = 0xFF000000u;
        int capH = 0;
        int stem = 0;        // width of a capital's stem (I, H) in the game's letters
        int bolder = 0;      // columns added to (or, below 0, taken from) the drawn shapes to match it
    } g_Style;

    int Luma(uint32_t c) { return ((c & 0xFF) * 3 + ((c >> 8) & 0xFF) * 6 + ((c >> 16) & 0xFF)) / 10; }

    // 0 middle, 1 lit edge, 2 dark edge, for each pixel of a letter's shape
    // (m: w x h, 1 = ink). The menus' stems are 5 pixels: lit, bright,
    // bright, dark, dark; thin strokes keep a lit pixel and one dark.
    std::vector<uint8_t> Classify(const std::vector<uint8_t>& m, int w, int h)
    {
        std::vector<int> dl(m.size()), dr(m.size()), du(m.size()), dd(m.size());
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x) { size_t i = (size_t)y * w + x; dl[i] = m[i] ? (x ? dl[i - 1] : 0) + 1 : 0; }
            for (int x = w - 1; x >= 0; --x) { size_t i = (size_t)y * w + x; dr[i] = m[i] ? (x < w - 1 ? dr[i + 1] : 0) + 1 : 0; }
        }
        for (int x = 0; x < w; ++x)
        {
            for (int y = 0; y < h; ++y) { size_t i = (size_t)y * w + x; du[i] = m[i] ? (y ? du[i - w] : 0) + 1 : 0; }
            for (int y = h - 1; y >= 0; --y) { size_t i = (size_t)y * w + x; dd[i] = m[i] ? (y < h - 1 ? dd[i + w] : 0) + 1 : 0; }
        }
        std::vector<uint8_t> cls(m.size(), 0);
        for (size_t i = 0; i < m.size(); ++i)
        {
            if (!m[i]) continue;
            const int wid = dl[i] + dr[i] - 1, hei = du[i] + dd[i] - 1;
            const bool dark = (dr[i] <= 2 && wid >= 4 && dl[i] >= 3) || (dr[i] == 1 && wid >= 2 && wid < 4) ||
                              (dd[i] <= 2 && hei >= 4 && du[i] >= 3) || (dd[i] == 1 && hei >= 2 && hei < 4);
            cls[i] = dark ? 2 : (dl[i] == 1 || du[i] == 1) ? 1 : 0;
        }
        return cls;
    }

    void LearnStyle()
    {
        if (g_Style.learnt) return;
        g_Style.learnt = true;
        g_Style.capH = CapHeightOf(g_Glyphs);
        const int H = kAbove + kBelow;
        std::map<uint32_t, int> counts[4];
        for (const auto& kv : g_Glyphs)
        {
            const uint32_t c = kv.first;
            const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0x0410 && c <= 0x044F);
            const Glyph& g = kv.second;
            if (!letter || g.w <= 0) continue;
            std::vector<uint8_t> m((size_t)g.w * H, 0);
            for (size_t i = 0; i < m.size(); ++i) m[i] = (g.px[i] >> 24) && Luma(g.px[i]) >= 45;
            std::vector<uint8_t> cls = Classify(m, g.w, H);
            for (size_t i = 0; i < m.size(); ++i)
            {
                if (!(g.px[i] >> 24)) continue;
                counts[m[i] ? cls[i] : 3][g.px[i] | 0xFF000000u]++;
            }
        }
        // the stem: the longest run of letter pixels across the middle of I
        // or T (Т) - a lone stem there
        for (uint32_t c : std::initializer_list<uint32_t>{ (uint32_t)'I', (uint32_t)'T', 0x0422u })
        {
            auto it = g_Glyphs.find(c);
            if (it == g_Glyphs.end() || it->second.w <= 0 || g_Style.capH <= 0) continue;
            const Glyph& g = it->second;
            const int y = kAbove - g_Style.capH / 2;
            int run = 0, best = 0;
            for (int x = 0; x < g.w; ++x)
            {
                const uint32_t px = g.px[(size_t)y * g.w + x];
                run = ((px >> 24) && Luma(px) >= 45) ? run + 1 : 0;
                best = std::max(best, run);
            }
            g_Style.stem = best;
            break;
        }
        uint32_t* out[4] = { &g_Style.middle, &g_Style.lit, &g_Style.dark, &g_Style.shadow };
        for (int k = 0; k < 4; ++k)
        {
            int best = 0;
            for (const auto& c : counts[k]) if (c.second > best) { best = c.second; *out[k] = c.first; }
        }
        LOG_WARNING("GameFont: letter colours learnt, capitals " + ToStr(g_Style.capH) + " px");
    }

    // The shape of a character at 1x: m (w x rows), rows [0, baseRow) above
    // the baseline.
    struct Shape
    {
        int w = 0, h = 0, baseRow = 0;
        std::vector<uint8_t> m;
        bool At(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h && m[(size_t)y * w + x]; }
    };

    bool DrawShape(uint32_t cp, Shape& s);

    // menufont.ttf, at 4x the size where its capitals are as tall as the
    // game's (drawn at 4x, then each 4x4 block is one pixel).
    TTF_Font* g_pDrawFont = nullptr;
    bool g_DrawTried = false;

    std::string DrawFontPath()
    {
        const std::string candidates[] = {
            Platform::BundlePath("menufont.ttf"),
            "menufont.ttf",
            "ThirdParty/Fonts/EBGaramond/EBGaramond-ReClaw.ttf",
            "../../ThirdParty/Fonts/EBGaramond/EBGaramond-ReClaw.ttf",
        };
        for (const std::string& c : candidates)
            if (FILE* f = fopen(c.c_str(), "rb")) { fclose(f); return c; }
        return "";
    }

    bool OpenDrawFont()
    {
        if (g_DrawTried) return g_pDrawFont != nullptr;
        g_DrawTried = true;
        LearnStyle();
        const std::string path = DrawFontPath();
        if (path.empty() || g_Style.capH <= 0)
        {
            LOG_WARNING("GameFont: no menufont.ttf - letters the game lacks are not drawn");
            return false;
        }
        if (!TTF_WasInit()) TTF_Init();
        TTF_Font* probe = TTF_OpenFont(path.c_str(), 200);
        if (!probe) return false;
        int minx, maxx, miny, maxy, adv;
        const int capRef = TTF_GlyphMetrics(probe, 'H', &minx, &maxx, &miny, &maxy, &adv) == 0 ? maxy : 0;
        TTF_CloseFont(probe);
        if (capRef <= 0) return false;
        const int size = (int)std::lround(200.0 * g_Style.capH * 4 / capRef);
        g_pDrawFont = TTF_OpenFont(path.c_str(), size);
        if (!g_pDrawFont) return false;
        // as heavy as the game's letters: the mean width of the strokes (runs
        // of ink across each row) of the same capitals, the game's and drawn
        {
            double sumG = 0, sumD = 0;
            int nG = 0, nD = 0;
            const int H = kAbove + kBelow;
            for (uint32_t c : std::initializer_list<uint32_t>{ (uint32_t)'O', (uint32_t)'H', (uint32_t)'E', (uint32_t)'N', (uint32_t)'D',
                                0x041Eu, 0x041Du, 0x0415u, 0x041Fu, 0x0422u })
            {
                auto it = g_Glyphs.find(c);
                Shape d;
                if (it == g_Glyphs.end() || !g_CutCodes.count(c) || !DrawShape(c, d)) continue;
                const Glyph& g = it->second;
                for (int y = kAbove - g_Style.capH + 1; y <= kAbove; ++y)
                    for (int x = 0, run = 0; x <= g.w; ++x)
                    {
                        const uint32_t px = x < g.w ? g.px[(size_t)y * g.w + x] : 0;
                        if ((px >> 24) && Luma(px) >= 45) { ++run; continue; }
                        if (run) { sumG += run; ++nG; run = 0; }
                    }
                for (int y = d.baseRow - g_Style.capH; y < d.baseRow; ++y)
                    for (int x = 0, run = 0; x <= d.w; ++x)
                    {
                        if (d.At(x, y)) { ++run; continue; }
                        if (run) { sumD += run; ++nD; run = 0; }
                    }
                (void)H;
            }
            if (nG > 0 && nD > 0)
                g_Style.bolder = std::max(-3, std::min(4, (int)std::lround(sumG / nG - sumD / nD)));
            if (g_Style.stem <= 0 && nG > 0) g_Style.stem = (int)std::lround(sumG / nG);   // (no I or T to measure)
        }
        LOG_WARNING("GameFont: " + path + " for the letters the game lacks (" + ToStr(size) + " pt at 4x, stems " +
                    ToStr(g_Style.stem) + " px, +" + ToStr(g_Style.bolder) + ")");
        return true;
    }

    bool DrawShape(uint32_t cp, Shape& s)
    {
        if (!g_pDrawFont || cp > 0xFFFF || !TTF_GlyphIsProvided(g_pDrawFont, (Uint16)cp)) return false;
        char utf8[5] = {};
        if (cp < 0x80) utf8[0] = (char)cp;
        else if (cp < 0x800) { utf8[0] = (char)(0xC0 | (cp >> 6)); utf8[1] = (char)(0x80 | (cp & 0x3F)); }
        else { utf8[0] = (char)(0xE0 | (cp >> 12)); utf8[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); utf8[2] = (char)(0x80 | (cp & 0x3F)); }
        SDL_Color white = { 255, 255, 255, 255 };
        SDL_Surface* raw = TTF_RenderUTF8_Blended(g_pDrawFont, utf8, white);
        if (!raw) return false;
        SDL_Surface* surf = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
        SDL_FreeSurface(raw);
        if (!surf) return false;
        const int asc = TTF_FontAscent(g_pDrawFont);
        const int pad = (4 - asc % 4) % 4;   // the baseline on a 4-pixel row
        s.w = (surf->w + 3) / 4;
        s.h = (surf->h + pad + 3) / 4;
        s.baseRow = (asc + pad) / 4;
        s.m.assign((size_t)s.w * s.h, 0);
        SDL_LockSurface(surf);
        for (int y = 0; y < s.h; ++y)
            for (int x = 0; x < s.w; ++x)
            {
                int sum = 0;
                for (int j = 0; j < 4; ++j)
                {
                    const int sy = y * 4 + j - pad;
                    if (sy < 0 || sy >= surf->h) continue;
                    const uint32_t* row = (const uint32_t*)((const uint8_t*)surf->pixels + (size_t)sy * surf->pitch);
                    for (int i = 0; i < 4; ++i)
                    {
                        const int sx = x * 4 + i;
                        if (sx < surf->w) sum += row[sx] >> 24;
                    }
                }
                s.m[(size_t)y * s.w + x] = sum / 16 > 100;
            }
        SDL_UnlockSurface(surf);
        SDL_FreeSurface(surf);
        // heavier strokes, like the game's (each ink pixel also to the right,
        // and from 2 columns on, also below)
        if (g_Style.bolder > 0)
        {
            Shape b = s;
            const int down = g_Style.bolder / 2;
            b.w = s.w + g_Style.bolder;
            b.m.assign((size_t)b.w * b.h, 0);
            for (int y = 0; y < s.h; ++y)
                for (int x = 0; x < s.w; ++x)
                    if (s.m[(size_t)y * s.w + x])
                        for (int j = 0; j <= down && y + j < b.h; ++j)
                            for (int k = 0; k <= g_Style.bolder; ++k) b.m[(size_t)(y + j) * b.w + x + k] = 1;
            s = b;
        }
        // lighter strokes: only the ones thicker than the game's stems lose
        // pixels on their right (thin strokes and hairlines stay)
        if (g_Style.bolder < 0 && g_Style.stem > 0)
            for (int y = 0; y < s.h; ++y)
            {
                int run = 0;
                for (int x = 0; x <= s.w; ++x)
                {
                    const bool ink = x < s.w && s.m[(size_t)y * s.w + x];
                    if (ink) { ++run; continue; }
                    const int cut = std::min(run - g_Style.stem, -g_Style.bolder);
                    for (int k = 1; k <= cut; ++k) s.m[(size_t)y * s.w + x - k] = 0;
                    run = 0;
                }
            }
        return true;
    }

    // A shape coloured like the game's letters, shadow included, onto a glyph
    // (x0 / dy: where; the shadow only where the glyph has no ink yet).
    void Paint(Glyph& g, const Shape& s, int x0, int dy)
    {
        const int H = kAbove + kBelow;
        std::vector<uint8_t> cls = Classify(s.m, s.w, s.h);
        auto put = [&](int x, int y, uint32_t c, bool onlyEmpty) {
            const int gx = x + x0, gy = y - s.baseRow + kAbove + 1 + dy;
            if (gx < 0 || gx >= g.w || gy < 0 || gy >= H) return;
            uint32_t& p = g.px[(size_t)gy * g.w + gx];
            if (onlyEmpty && (p >> 24)) return;
            p = c;
        };
        for (int y = 0; y <= s.h; ++y)
            for (int x = 0; x <= s.w; ++x)
                if (!s.At(x, y) && (s.At(x - 1, y) || s.At(x, y - 1) || s.At(x - 1, y - 1))) put(x, y, g_Style.shadow, true);
        const uint32_t colours[3] = { g_Style.middle, g_Style.lit, g_Style.dark };
        for (int y = 0; y < s.h; ++y)
            for (int x = 0; x < s.w; ++x)
                if (s.m[(size_t)y * s.w + x]) put(x, y, colours[cls[(size_t)y * s.w + x]], false);
    }

    bool InkBox(const Shape& s, int& x0, int& x1, int& y0)
    {
        x0 = s.w; x1 = -1; y0 = s.h;
        for (int y = 0; y < s.h; ++y)
            for (int x = 0; x < s.w; ++x)
                if (s.m[(size_t)y * s.w + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); }
        return x1 >= x0;
    }

    // 3. the whole character from menufont.ttf
    bool DrawStyled(uint32_t cp, Glyph& out)
    {
        Shape s;
        if (!DrawShape(cp, s)) return false;
        out.w = s.w + 1;
        out.px.assign((size_t)out.w * (kAbove + kBelow), 0);
        Paint(out, s, 0, 0);
        return true;
    }

    // 2. the game's letter with the mark of menufont.ttf's own letter: what
    // the marked letter has more than the plain one there, put where it sits
    // on the game's letter.
    bool DrawMark(uint32_t cp, uint32_t baseCp, const Glyph& base, Glyph& out)
    {
        Shape marked, plain;
        if (!DrawShape(cp, marked) || !DrawShape(baseCp, plain)) return false;
        Shape mark = marked;
        int count = 0;
        for (int y = 0; y < mark.h; ++y)
            for (int x = 0; x < mark.w; ++x)
            {
                bool near = false;
                for (int j = -1; j <= 1 && !near; ++j)
                    for (int i = -1; i <= 1 && !near; ++i) near = plain.At(x + i, y + j);
                if (near) mark.m[(size_t)y * mark.w + x] = 0;
                count += mark.m[(size_t)y * mark.w + x];
            }
        if (count < 2) return false;
        int px0, px1, py0, mx0, mx1, my0;
        if (!InkBox(plain, px0, px1, py0) || !InkBox(mark, mx0, mx1, my0)) return false;
        // the game's letter: its ink columns and its top (its gold, not the shadow)
        const int H = kAbove + kBelow;
        int bx0 = base.w, bx1 = -1, by0 = H;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < base.w; ++x)
            {
                const uint32_t c = base.px[(size_t)y * base.w + x];
                if ((c >> 24) && Luma(c) >= 45) { bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); }
            }
        if (bx1 < bx0) return false;
        // across: the mark keeps its place against the letter's middle
        int dx = (bx0 + bx1) / 2 - (px0 + px1) / 2;
        // up and down: a mark above follows the letter's top, one below or
        // through it stays on the baseline
        const int plainTop = py0 - plain.baseRow + kAbove + 1;
        const bool above = my0 < py0;
        const int dy = above ? by0 - plainTop : 0;
        // room for a mark wider than the letter (Ą's ogonek, Ç's cedilla)
        const int left = std::max(0, -(mx0 + dx));
        const int right = std::max(0, mx1 + dx + 2 - base.w + left);
        out.w = base.w + left + right;
        out.px.assign((size_t)out.w * H, 0);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < base.w; ++x) out.px[(size_t)y * out.w + x + left] = base.px[(size_t)y * base.w + x];
        Paint(out, mark, dx + left, dy);
        return true;
    }

    // Letters made since the start (each made once).
    std::map<uint32_t, int> g_Making;

    const Glyph* Complete(uint32_t cp)
    {
        if (!g_Ok || cp < 0x21 || g_Making.count(cp)) return nullptr;
        g_Making[cp] = 1;
        Glyph made;
        bool ok = false;
        // (1. another release's letters are already among them: Harvest())
        // 2. its plain letter with the mark drawn on it
        if (!ok)
            if (uint32_t base = DecompBase(cp))
                if (const Glyph* b = FindGlyph(base))
                {
                    const Glyph plain = *b;
                    ok = OpenDrawFont() && DrawMark(cp, base, plain, made);
                }
        // 3. drawn whole
        if (!ok) ok = OpenDrawFont() && DrawStyled(cp, made);
        g_Making.erase(cp);
        if (!ok) return nullptr;
        return &(g_Glyphs[cp] = made);
    }

    uint32_t Upper(uint32_t cp)
    {
        if (cp >= 'a' && cp <= 'z') return cp - 32;
        if (cp == 0x00DF) return 0x1E9E;                           // ß -> ẞ
        if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;
        if (cp == 0xFF) return 0x0178;
        if (cp >= 0x0100 && cp <= 0x0137 && (cp & 1)) return cp - 1;
        if (cp >= 0x0139 && cp <= 0x0148 && !(cp & 1)) return cp - 1;
        if (cp >= 0x014A && cp <= 0x0177 && (cp & 1)) return cp - 1;
        if (cp >= 0x0179 && cp <= 0x017E && !(cp & 1)) return cp - 1;
        if (cp >= 0x0430 && cp <= 0x044F) return cp - 32;
        if (cp >= 0x0450 && cp <= 0x045F) return cp - 80;
        if (cp == 0x0491) return 0x0490;
        return cp;
    }

    // Kerning after L (and Ł): its picture keeps the room of the letter's
    // top-right, so "FIL TR", "KL ASYCZNE" looked broken; the next letter
    // moves in until the gap is like between other letters.
    const Glyph* FindGlyph(uint32_t cp)
    {
        auto it = g_Glyphs.find(cp);
        if (it != g_Glyphs.end()) return &it->second;
        // made from another release, from the plain letter and a mark, or drawn
        if (const Glyph* made = Complete(cp)) return made;
        it = g_Glyphs.find(BaseLetter(cp));
        if (it == g_Glyphs.end() && g_MixedCase)
        {
            // a letter the menus have only in the other case
            if (uint32_t o = OtherCase(cp))
            {
                it = g_Glyphs.find(o);
                if (it == g_Glyphs.end()) it = g_Glyphs.find(BaseLetter(o));
            }
        }
        return it == g_Glyphs.end() ? nullptr : &it->second;
    }

    // The narrowest gap between two letters side by side (-1: none found).
    int MinGap(const Glyph& a, const Glyph& b)
    {
        const int GH = kAbove + kBelow;
        int best = -1;
        for (int y = 0; y < GH; ++y)
        {
            int right = -1;   // a's ink, this row and the ones next to it
            for (int yy = std::max(0, y - 1); yy <= std::min(GH - 1, y + 1); ++yy)
                for (int x = a.w - 1; x > right; --x)
                    if (a.px[(size_t)yy * a.w + x] >> 24) { right = x; break; }
            if (right < 0) continue;
            int left = -1;
            for (int x = 0; x < b.w; ++x)
                if (b.px[(size_t)y * b.w + x] >> 24) { left = x; break; }
            if (left < 0) continue;
            const int gap = (a.w - 1 - right) + left;
            if (best < 0 || gap < best) best = gap;
        }
        return best;
    }

    int s_Gap = -1;   // (GameFont::Reset)

    int NormalGap()
    {
        if (s_Gap >= 0) return s_Gap;
        const char* letters = "ABCDEFGHIKMNOPRSTUWYZ";
        std::vector<int> gaps;
        for (const char* p = letters; *p; ++p)
            for (const char* q = letters; *q; ++q)
            {
                const Glyph* a = FindGlyph((uint32_t)*p);
                const Glyph* b = FindGlyph((uint32_t)*q);
                if (!a || !b) continue;
                const int g = MinGap(*a, *b);
                if (g >= 0) gaps.push_back(g);
            }
        if (gaps.empty()) return s_Gap = 0;
        std::sort(gaps.begin(), gaps.end());
        return s_Gap = gaps[gaps.size() / 2];
    }

    int Kern(uint32_t prev, uint32_t next)
    {
        if (prev != 'L' && prev != 0x0141) return 0;
        const Glyph* a = FindGlyph(prev);
        const Glyph* b = FindGlyph(next);
        if (!a || !b) return 0;
        const int gap = MinGap(*a, *b);
        return gap < 0 ? 0 : std::max(0, gap - NormalGap());
    }

    uint32_t Blend(uint32_t dst, uint32_t src)
    {
        uint32_t sa = src >> 24;
        if (sa == 255) return src;
        if (sa == 0) return dst;
        uint32_t da = dst >> 24;
        uint32_t oa = sa + da * (255 - sa) / 255;
        if (oa == 0) return 0;
        uint32_t out = oa << 24;
        for (int sh = 0; sh <= 16; sh += 8)
        {
            uint32_t sc = (src >> sh) & 0xFF, dc = (dst >> sh) & 0xFF;
            uint32_t c = (sc * sa + dc * da * (255 - sa) / 255) / oa;
            out |= (std::min<uint32_t>(c, 255)) << sh;
        }
        return out;
    }

    // Selected item: a light glow around the letters, then the letters a
    // bit brighter (px: W x H RGBA, the letters on a transparent ground).
    void ActiveLook(std::vector<uint32_t>& px, int W, int H)
    {
        std::vector<uint8_t> a((size_t)W * H), glow((size_t)W * H, 0);
        for (size_t i = 0; i < px.size(); ++i) a[i] = (uint8_t)(px[i] >> 24);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                int m = 0;
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx)
                    {
                        int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                        int v = a[(size_t)yy * W + xx];
                        if (dx * dx + dy * dy > 5) v = v / 2;
                        m = std::max(m, v);
                    }
                glow[(size_t)y * W + x] = (uint8_t)m;
            }
        std::vector<uint32_t> out((size_t)W * H, 0);
        for (size_t i = 0; i < px.size(); ++i)
        {
            uint32_t g = glow[i] * 85 / 100;
            uint32_t halo = (g << 24) | (0xD8u << 16) | (0xF4u << 8) | 0xFFu;   // RGBA little end: R=FF G=F4 B=D8
            uint32_t c = px[i];
            if (c >> 24)
            {
                uint32_t r = std::min<uint32_t>(255, (c & 0xFF) * 115 / 100 + 30);
                uint32_t gg = std::min<uint32_t>(255, ((c >> 8) & 0xFF) * 115 / 100 + 30);
                uint32_t b = std::min<uint32_t>(255, ((c >> 16) & 0xFF) * 115 / 100 + 25);
                c = (c & 0xFF000000u) | (b << 16) | (gg << 8) | r;
            }
            out[i] = Blend(halo, c);
        }
        px.swap(out);
    }

    bool LoadPcx(const std::string& path, Pic& pic)
    {
        if (!g_pApp || !g_pApp->GetResourceMgr()) return false;
        Resource res(path);
        shared_ptr<ResourceHandle> h = g_pApp->GetResourceMgr()->VGetHandle(&res);
        return h && h->GetDataBuffer() && DecodePcx(h->GetDataBuffer(), h->GetSize(), pic);
    }
}

namespace GameFont
{
    int ExtraTop() { return kAbove - kOriginalAbove; }

    bool MixedCase() { return Available() && g_MixedCase; }

    void Reset()
    {
        g_Tried = false;
        g_Ok = false;
        g_English = false;
        g_MixedCase = false;
        g_Pics.clear();
        g_Glyphs.clear();
        g_Underline = Glyph();
        s_Gap = -1;
        kSources = kSourcesPl; kSourceCount = 0;
        kGlyphs = kGlyphsPl; kGlyphCount = 0;
        kUnderlineSource = 0;
        kUnderlineX0 = 3; kUnderlineX1 = 39;
        // the whole font: made again from the new release
        g_Harvest.clear();
        g_HarvestDone = false;
        g_CutCodes.clear();
        g_Making.clear();
        g_Style = LetterStyle();
        if (g_pDrawFont) TTF_CloseFont(g_pDrawFont);
        g_pDrawFont = nullptr;
        g_DrawTried = false;
    }

    int ExportFromData(const std::string& data, const std::string& code, const std::string& out,
                       const std::vector<std::pair<std::string, std::string>>& others)
    {
        std::unique_ptr<IResourceFile> file(OpenData(data));
        if (!file) { fprintf(stderr, "cannot open %s\n", data.c_str()); return 1; }
        Reset();
        g_CliCode = code;
        g_CliOthers = others;
        g_pAltFile = file.get();
        Build(code, false);
        const bool ok = g_Ok && ExportSheet(out);
        g_pAltFile = nullptr;
        Reset();
        g_CliCode.clear();
        g_CliOthers.clear();
        fprintf(stderr, ok ? "menu letters written to %s\n" : "no menu letters (%s)\n", out.c_str());
        return ok ? 0 : 1;
    }

    // Every letter of the languages ReClaw has texts for, and then some
    // (Czech, Slovak, Hungarian, Ukrainian), in rows; for the player to see
    // what the menus can show. save/menu_font_<code>.png
    bool ExportSheet(const std::string& path)
    {
        if (!Available()) return false;
        static const char* kRows[] = {
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789",
            "abcdefghijklmnopqrstuvwxyz .,:;!?-'\"()/&%+",
            "\xC4\x84\xC4\x86\xC4\x98\xC5\x81\xC5\x83\xC3\x93\xC5\x9A\xC5\xB9\xC5\xBB "
                "\xC4\x85\xC4\x87\xC4\x99\xC5\x82\xC5\x84\xC3\xB3\xC5\x9B\xC5\xBA\xC5\xBC "
                "\xC3\x84\xC3\x96\xC3\x9C\xE1\xBA\x9E \xC3\xA4\xC3\xB6\xC3\xBC\xC3\x9F",
            "\xC3\x80\xC3\x82\xC3\x86\xC3\x87\xC3\x88\xC3\x89\xC3\x8A\xC3\x8B\xC3\x8E\xC3\x8F\xC3\x94\xC5\x92\xC3\x99\xC3\x9B\xC5\xB8 "
                "\xC3\xA0\xC3\xA2\xC3\xA6\xC3\xA7\xC3\xA8\xC3\xA9\xC3\xAA\xC3\xAB\xC3\xAE\xC3\xAF\xC3\xB4\xC5\x93\xC3\xB9\xC3\xBB\xC3\xBF",
            "\xC3\x81\xC3\x8D\xC3\x91\xC3\x9A\xC3\x8C\xC3\x92\xC3\x83\xC3\x95 \xC3\xA1\xC3\xAD\xC3\xB1\xC3\xBA\xC3\xAC\xC3\xB2\xC3\xA3\xC3\xB5 \xC2\xA1\xC2\xBF\xC2\xAB\xC2\xBB",
            "\xC4\x8C\xC4\x8E\xC4\x9A\xC5\x87\xC5\x98\xC5\xA0\xC5\xA4\xC5\xAE\xC5\xBD\xC4\xB9\xC4\xBD\xC5\x94\xC5\x90\xC5\xB0 "
                "\xC4\x8D\xC4\x8F\xC4\x9B\xC5\x88\xC5\x99\xC5\xA1\xC5\xA5\xC5\xAF\xC5\xBE\xC4\xBA\xC4\xBE\xC5\x95\xC5\x91\xC5\xB1",
            "\xD0\x90\xD0\x91\xD0\x92\xD0\x93\xD0\x94\xD0\x95\xD0\x81\xD0\x96\xD0\x97\xD0\x98\xD0\x99\xD0\x9A\xD0\x9B\xD0\x9C\xD0\x9D\xD0\x9E\xD0\x9F"
                "\xD0\xA0\xD0\xA1\xD0\xA2\xD0\xA3\xD0\xA4\xD0\xA5\xD0\xA6\xD0\xA7\xD0\xA8\xD0\xA9\xD0\xAA\xD0\xAB\xD0\xAC\xD0\xAD\xD0\xAE\xD0\xAF \xD0\x84\xD0\x86\xD0\x87\xD2\x90",
            "\xD0\xB0\xD0\xB1\xD0\xB2\xD0\xB3\xD0\xB4\xD0\xB5\xD1\x91\xD0\xB6\xD0\xB7\xD0\xB8\xD0\xB9\xD0\xBA\xD0\xBB\xD0\xBC\xD0\xBD\xD0\xBE\xD0\xBF"
                "\xD1\x80\xD1\x81\xD1\x82\xD1\x83\xD1\x84\xD1\x85\xD1\x86\xD1\x87\xD1\x88\xD1\x89\xD1\x8A\xD1\x8B\xD1\x8C\xD1\x8D\xD1\x8E\xD1\x8F \xD1\x94\xD1\x96\xD1\x97\xD2\x91",
        };
        const int H = kAbove + kBelow, gap = 3;
        std::vector<std::vector<const Glyph*>> rows;
        int W = 1;
        for (const char* r : kRows)
        {
            std::vector<const Glyph*> row;
            int w = 0;
            const std::string text(r);
            for (size_t i = 0; i < text.size();)
            {
                const unsigned char c = (unsigned char)text[i];
                const int n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
                uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
                for (int k = 1; k < n && i + k < text.size(); ++k) cp = (cp << 6) | ((unsigned char)text[i + k] & 0x3F);
                i += n;
                const Glyph* g = cp == ' ' ? nullptr : FindGlyph(cp);
                row.push_back(g);
                w += (g ? g->w : kSpace) + gap;
            }
            rows.push_back(row);
            W = std::max(W, w + 8);
        }
        const int rowH = H + 6, Ht = rowH * (int)rows.size() + 8;
        std::vector<uint32_t> img((size_t)W * Ht, 0xFF3C1E1Eu);   // dark green-blue ground
        int y0 = 4;
        for (const auto& row : rows)
        {
            int x = 4;
            for (const Glyph* g : row)
            {
                if (!g) { x += kSpace + gap; continue; }
                for (int y = 0; y < H; ++y)
                    for (int gx = 0; gx < g->w; ++gx)
                    {
                        const uint32_t c = g->px[(size_t)y * g->w + gx];
                        if ((c >> 24) && x + gx < W) img[(size_t)(y0 + y) * W + x + gx] = c;
                    }
                x += g->w + gap;
            }
            y0 += rowH;
        }
        size_t len = 0;
        void* png = tdefl_write_image_to_png_file_in_memory(img.data(), W, Ht, 4, &len);
        if (!png) return false;
        bool ok = false;
        if (FILE* f = fopen(path.c_str(), "wb"))
        {
            ok = fwrite(png, 1, len, f) == len;
            fclose(f);
        }
        mz_free(png);
        if (ok) LOG_WARNING("GameFont: all the letters in " + path);
        return ok;
    }

    bool Available()
    {
        if (!g_Tried)
        {
            Build(Lang::DataCode(), false);
            // PC: every letter once as a picture for the player to look at
            // (save/menu_font_<code>.png; deleted, it is written again)
            if (g_Ok && !Platform::IsConsole())
            {
                const std::string sheet = Platform::DataDir() + "menu_font_" + Lang::DataCode() + ".png";
                if (FILE* f = fopen(sheet.c_str(), "rb")) fclose(f);
                else ExportSheet(sheet);
            }
        }
        return g_Ok;
    }

    bool RenderPixels(const std::string& utf8, Look look, int underline, Pixels& out)
    {
        if (!Available()) return false;
        // Menus with small letters lack some letters altogether: no text
        // with holes in it (the callers use an ordinary font then).
        if (g_MixedCase && !Covers(utf8)) return false;
        // Texts in another language than the game data (Options > Language >
        // interface): only when the release's letters have all of them
        if (Lang::Mismatch() && !Covers(utf8)) return false;

        // Lines of glyph codes.
        std::vector<std::vector<uint32_t>> lines(1);
        for (uint32_t cp : Decode(utf8))
        {
            if (cp == '|' || cp == '\n') lines.emplace_back();
            else lines.back().push_back(cp);
        }
        auto lineWidth = [](const std::vector<uint32_t>& l) {
            int w = 0;
            uint32_t prev = 0;
            for (uint32_t cp : l)
            {
                const Glyph* g = FindGlyph(cp);
                w += g ? g->w - Kern(prev, cp) : kSpace;
                prev = cp;
            }
            return w;
        };
        int textW = 1;
        for (auto& l : lines) textW = std::max(textW, lineWidth(l));
        const int GH = kAbove + kBelow;
        const int W = textW + 2 * kPad;
        const int H = (int)lines.size() * GH + ((int)lines.size() - 1) * kLineGap + kPad;
        std::vector<uint32_t> px((size_t)W * H, 0);

        int letterIndex = 0;
        for (size_t li = 0; li < lines.size(); ++li)
        {
            int x = kPad + (textW - lineWidth(lines[li])) / 2;
            int top = (int)li * (GH + kLineGap);
            int lineStart = x;
            uint32_t prev = 0;
            for (uint32_t cp : lines[li])
            {
                const Glyph* pg = FindGlyph(cp);
                if (!pg) { x += kSpace; prev = cp; continue; }
                x -= Kern(prev, cp);
                prev = cp;
                const Glyph& g = *pg;
                for (int y = 0; y < GH; ++y)
                    for (int gx = 0; gx < g.w; ++gx)
                    {
                        uint32_t c = g.px[(size_t)y * g.w + gx];
                        if (c >> 24) px[(size_t)(top + y) * W + x + gx] = Blend(px[(size_t)(top + y) * W + x + gx], c);
                    }
                if (underline == letterIndex)
                {
                    for (int y = 1; y < kBelow; ++y)
                        for (int gx = 1; gx < g.w - 1; ++gx)
                        {
                            uint32_t c = g_Underline.px[y];
                            size_t at = (size_t)(top + kAbove + y) * W + x + gx;
                            if (c >> 24) px[at] = c;
                        }
                }
                x += g.w;
                letterIndex++;
            }
            if (underline == -2)
            {
                for (int y = 1; y < kBelow; ++y)
                    for (int ux = lineStart + 1; ux < x - 1; ++ux)
                    {
                        uint32_t c = g_Underline.px[y];
                        if (c >> 24) px[(size_t)(top + kAbove + y) * W + ux] = c;
                    }
            }
        }

        if (look == Look::Disabled)
        {
            for (uint32_t& c : px)
            {
                if (!(c >> 24)) continue;
                uint32_t r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
                uint32_t l = (r * 30 + g * 59 + b * 11) / 100 * 55 / 100;
                uint32_t a = (c >> 24) * 8 / 10;
                c = (a << 24) | (l << 16) | (l << 8) | l;
            }
        }
        else if (look == Look::Active)
        {
            ActiveLook(px, W, H);
        }

        out.w = W;
        out.h = H;
        out.px.swap(px);
        return true;
    }

    // A copy at w x h: smooth (bilinear) when bigger, averaged when smaller.
    Pixels Resize(const Pixels& p, int w, int h)
    {
        Pixels out;
        out.w = std::max(1, w);
        out.h = std::max(1, h);
        out.px.assign((size_t)out.w * out.h, 0);
        if (out.w <= p.w && out.h <= p.h)
        {
            for (int y = 0; y < out.h; ++y)
                for (int x = 0; x < out.w; ++x)
                {
                    int sx0 = x * p.w / out.w, sx1 = std::max(sx0 + 1, (x + 1) * p.w / out.w);
                    int sy0 = y * p.h / out.h, sy1 = std::max(sy0 + 1, (y + 1) * p.h / out.h);
                    uint32_t r = 0, g = 0, b = 0, a = 0, n = 0;
                    for (int sy = sy0; sy < sy1; ++sy)
                        for (int sx = sx0; sx < sx1; ++sx)
                        {
                            uint32_t c = p.px[(size_t)sy * p.w + sx], ca = c >> 24;
                            r += (c & 0xFF) * ca; g += ((c >> 8) & 0xFF) * ca; b += ((c >> 16) & 0xFF) * ca;
                            a += ca; n++;
                        }
                    if (!a) continue;
                    out.px[(size_t)y * out.w + x] = ((a / n) << 24) | ((b / a) << 16) | ((g / a) << 8) | (r / a);
                }
            return out;
        }
        for (int y = 0; y < out.h; ++y)
        {
            float fy = (y + 0.5f) * p.h / out.h - 0.5f;
            int y0 = std::max(0, std::min(p.h - 1, (int)std::floor(fy))), y1 = std::min(p.h - 1, y0 + 1);
            float ty = std::max(0.0f, std::min(1.0f, fy - y0));
            for (int x = 0; x < out.w; ++x)
            {
                float fx = (x + 0.5f) * p.w / out.w - 0.5f;
                int x0 = std::max(0, std::min(p.w - 1, (int)std::floor(fx))), x1 = std::min(p.w - 1, x0 + 1);
                float tx = std::max(0.0f, std::min(1.0f, fx - x0));
                const uint32_t c[4] = { p.px[(size_t)y0 * p.w + x0], p.px[(size_t)y0 * p.w + x1],
                                        p.px[(size_t)y1 * p.w + x0], p.px[(size_t)y1 * p.w + x1] };
                const float wgt[4] = { (1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty };
                float r = 0, g = 0, b = 0, a = 0;
                for (int k = 0; k < 4; ++k)
                {
                    float ca = (float)(c[k] >> 24) * wgt[k];
                    r += (c[k] & 0xFF) * ca; g += ((c[k] >> 8) & 0xFF) * ca; b += ((c[k] >> 16) & 0xFF) * ca;
                    a += ca;
                }
                if (a < 0.5f) continue;
                uint32_t A = (uint32_t)std::min(255.0f, a + 0.5f);
                out.px[(size_t)y * out.w + x] = (A << 24) | ((uint32_t)(b / a + 0.5f) << 16) |
                                                ((uint32_t)(g / a + 0.5f) << 8) | (uint32_t)(r / a + 0.5f);
            }
        }
        return out;
    }

    std::shared_ptr<Image> ToImage(Pixels& p)
    {
        Pixels* src = &p;
#if defined(__PSL1GHT__) || defined(__3DS__)
        // Software rendering scales the menu's pictures with plain sampling
        // (blocky letters at the PS3's 1.125x, the 3DS's 0.6x): the texture is
        // made at the size it is drawn at, smoothly, and placed by its own size.
        Pixels scaled;
        const double s = g_pApp ? g_pApp->GetWindowSize().y / 480.0 : 1.0;
        bool rescale = s > 0.1 && (s < 0.99 || s > 1.01);
#if defined(RECLAW_GPU)
        // GPU drawing: the GPU makes it bigger smoothly itself (the texture is
        // sampled linearly). Done here, on the PS3's CPU at 1080p, it took
        // ~0.1 s for every menu item and seven seconds for the whole menu.
        // (Smaller - the 3DS - is still averaged here: sharper.)
        const bool gpuScales = ReclawGpu_Active() && s > 1.01;
        if (gpuScales) rescale = false;
#endif
        if (rescale)
        {
            scaled = Resize(p, (int)(p.w * s), (int)(p.h * s));
            src = &scaled;
        }
#endif
        // RGBA bytes (R first) -> texture
        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(src->px.data(), src->w, src->h, 32, src->w * 4, SDL_PIXELFORMAT_ABGR8888);
        if (!surface) return nullptr;
        SDL_Texture* texture = SDL_CreateTextureFromSurface(g_pApp->GetRenderer(), surface);
        SDL_FreeSurface(surface);
        if (!texture) return nullptr;
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
#if defined(RECLAW_GPU)
        if (gpuScales) SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
#endif
        std::shared_ptr<Image> image(new Image(texture));
#if defined(RECLAW_SDL_SMOOTH)
        // menu letters: smoothed like the menu's PCX pictures ("POWROT")
        image->FollowSmoothing();
#endif
#if defined(__PSL1GHT__) || defined(__3DS__)
        if (rescale) image->SetLogicalSize(p.w, p.h);
#endif
        return image;
    }

    bool Covers(const std::string& utf8)
    {
        if (!Available()) return false;
        // Texts in another language than the game data: a marked letter
        // must be there itself (no Ą drawn as A, no Ü as U)
        const bool strict = Lang::Mismatch();
        for (uint32_t cp : Decode(utf8))
        {
            if (cp == ' ' || cp == '|' || cp == '\n') continue;
            if (const Glyph* g = FindGlyph(cp))
            {
                if (!strict || BaseLetter(cp) == cp || cp == 0x0451 || cp == 0x0401) continue;
                uint32_t o = g_MixedCase ? OtherCase(cp) : 0;
                if (g_Glyphs.count(cp) || (o && g_Glyphs.count(o))) continue;
                (void)g;
            }
            return false;
        }
        return true;
    }

    std::shared_ptr<Image> Render(const std::string& utf8, Look look, int underline)
    {
        Pixels p;
        if (!RenderPixels(utf8, look, underline, p)) return nullptr;
        return ToImage(p);
    }

    Pixels Scale(const Pixels& p, int percent)
    {
        Pixels out;
        out.w = std::max(1, p.w * percent / 100);
        out.h = std::max(1, p.h * percent / 100);
        out.px.assign((size_t)out.w * out.h, 0);
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x)
            {
                int sx0 = x * p.w / out.w, sx1 = std::max(sx0 + 1, (x + 1) * p.w / out.w);
                int sy0 = y * p.h / out.h, sy1 = std::max(sy0 + 1, (y + 1) * p.h / out.h);
                uint32_t r = 0, g = 0, b = 0, a = 0, n = 0;
                for (int sy = sy0; sy < sy1; ++sy)
                    for (int sx = sx0; sx < sx1; ++sx)
                    {
                        uint32_t c = p.px[(size_t)sy * p.w + sx], ca = c >> 24;
                        r += (c & 0xFF) * ca; g += ((c >> 8) & 0xFF) * ca; b += ((c >> 16) & 0xFF) * ca;
                        a += ca; n++;
                    }
                if (!a) continue;
                out.px[(size_t)y * out.w + x] = ((a / n) << 24) | ((b / a) << 16) | ((g / a) << 8) | (r / a);
            }
        return out;
    }

    void Paste(Pixels& dst, const Pixels& src, int x0, int y0)
    {
        for (int y = 0; y < src.h; ++y)
        {
            int ty = y0 + y;
            if (ty < 0 || ty >= dst.h) continue;
            for (int x = 0; x < src.w; ++x)
            {
                int tx = x0 + x;
                if (tx < 0 || tx >= dst.w) continue;
                uint32_t c = src.px[(size_t)y * src.w + x];
                uint32_t sa = c >> 24;
                if (!sa) continue;
                uint32_t& d = dst.px[(size_t)ty * dst.w + tx];
                if (sa == 255 || !(d >> 24)) { d = c; continue; }
                uint32_t o = 0xFF000000u;
                for (int sh = 0; sh <= 16; sh += 8)
                {
                    uint32_t sc = (c >> sh) & 0xFF, dc = (d >> sh) & 0xFF;
                    o |= ((sc * sa + dc * (255 - sa)) / 255) << sh;
                }
                d = o;
            }
        }
    }

    Pixels WithShadow(const Pixels& p, int dx, int dy, int alpha)
    {
        Pixels out;
        out.w = p.w + dx + 1;
        out.h = p.h + dy + 1;
        out.px.assign((size_t)out.w * out.h, 0);
        // shadow: the letters' alpha, blurred a little, dark brown
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x)
            {
                int sum = 0, n = 0;
                for (int oy = -1; oy <= 1; ++oy)
                    for (int ox = -1; ox <= 1; ++ox)
                    {
                        int sx = x - dx + ox, sy = y - dy + oy;
                        int w = (ox == 0 && oy == 0) ? 4 : 1;
                        n += w;
                        if (sx >= 0 && sy >= 0 && sx < p.w && sy < p.h) sum += w * (int)(p.px[(size_t)sy * p.w + sx] >> 24);
                    }
                uint32_t a = (uint32_t)(sum / n * alpha / 255);
                if (a) out.px[(size_t)y * out.w + x] = (a << 24) | (0x08u << 16) | (0x10u << 8) | 0x18u;
            }
        Paste(out, p, 0, 0);
        return out;
    }

    std::shared_ptr<Image> ActivePicture(const std::string& inactivePath, const std::string& activePath)
    {
        Pic in, act;
        if (!LoadPcx(inactivePath, in) || !LoadPcx(activePath, act)) return nullptr;
        if (in.w > act.w || in.h > act.h) return nullptr;
        // the normal picture's letters, where they are in the selected one
        // (the same size in the game's menus; otherwise centred)
        const int ox = (act.w - in.w) / 2, oy = (act.h - in.h) / 2;
        Pixels p;
        p.w = act.w; p.h = act.h;
        p.px.assign((size_t)p.w * p.h, 0);
        for (int y = 0; y < in.h; ++y)
            for (int x = 0; x < in.w; ++x)
                p.px[(size_t)(y + oy) * p.w + x + ox] = in.px[(size_t)y * in.w + x];
        ActiveLook(p.px, p.w, p.h);
        return ToImage(p);
    }
}

// ---------------------------------------------------------------- MenuFont
#include <SDL2/SDL_ttf.h>
#include "../Platform/Platform.h"
#include "../Util/PortSettings.h"

namespace MenuFont
{
    namespace
    {
        int g_Reclaw = -1;   // -1: not read from the settings yet

        struct PictureName { const char* file; const char* pl; const char* en; };
        // By the end of the picture's path (the same picture is used on
        // several pages). Polish texts as in the Polish release where known.
        const PictureName kPictures[] = {
            { "MAIN/014_TITLE.PCX", "Menu główne", "Main Menu" },
            { "MAIN/001_SINGLEPLAYER.PCX", "Jeden gracz", "Single Player" },
            { "MAIN/003_MULTIPLAYER.PCX", "Tryb wieloosobowy", "Multiplayer" },
            { "MAIN/005_REPLAYMOVIES.PCX", "Odtwórz film", "Replay Movies" },
            { "MAIN/008_OPTIONS.PCX", "Opcje", "Options" },
            { "MAIN/015_CREDITS.PCX", "Twórcy", "Credits" },
            { "MAIN/010_HELP.PCX", "Pomoc", "Help" },
            { "MAIN/012_QUIT.PCX", "Wyjście", "Quit" },
            { "QUIT/005_AREYOUSURE.PCX", "Na pewno wyjść?", "Are You Sure?" },
            { "QUIT/001_YES.PCX", "Tak", "Yes" },
            { "QUIT/003_NO.PCX", "Nie", "No" },
            { "REPLAYMOVIES/033_TITLE.PCX", "Odtwórz film", "Replay Movies" },
            { "REPLAYMOVIES/001_MOVIEONE.PCX", "Wybór scen", "Combined Cutscenes" },
            { "REPLAYMOVIES/004_MOVIETWO.PCX", "Wstęp", "Introduction" },
            { "REPLAYMOVIES/007_MOVIETHREE.PCX", "Ucieczka", "Escape" },
            { "REPLAYMOVIES/010_MOVIEFOUR.PCX", "Z lasu", "Out of the Woods" },
            { "REPLAYMOVIES/013_MOVIEFIVE.PCX", "Tawerna", "The Tavern" },
            { "REPLAYMOVIES/016_MOVIESIX.PCX", "Pościg", "The Chase" },
            { "REPLAYMOVIES/019_MOVIESEVEN.PCX", "Znowu razem", "Reunion" },
            { "REPLAYMOVIES/022_MOVIEEIGHT.PCX", "Wyspa tygrysów", "Tiger Island" },
            { "REPLAYMOVIES/025_MOVIENINE.PCX", "Spotykamy się znowu", "We Meet Again" },
            { "REPLAYMOVIES/028_MOVIETEN.PCX", "Ceremonia", "The Ceremony" },
            { "REPLAYMOVIES/031_BACK.PCX", "Powrót", "Back" },
            { "SINGLEPLAYER/014_TITLE.PCX", "Jeden gracz", "Single Player" },
            { "SINGLEPLAYER/001_NEWGAME.PCX", "Nowa gra", "New Game" },
            { "SINGLEPLAYER/003_LOADGAME.PCX", "Wczytaj grę", "Load Game" },
            { "SINGLEPLAYER/005_LOADCUSTOM.PCX", "Wczytaj poziom", "Load Custom Level" },
            { "SINGLEPLAYER/012_PREVIOUSMENU.PCX", "Powrót", "Back" },
            { "SINGLEPLAYER/NEW/001_TITLE.PCX", "Nowa gra", "New Game" },
            { "LEVELS/001_LEVELONE.PCX", "1. La Roca", "1. La Roca" },
            { "LEVELS/004_LEVELTWO.PCX", "2. Mury obronne", "2. The Battlements" },
            { "LEVELS/007_LEVELTHREE.PCX", "3. Leśna ścieżka", "3. The Footpath" },
            { "LEVELS/010_LEVELFOUR.PCX", "4. Ciemny las", "4. The Dark Woods" },
            { "LEVELS/013_LEVELFIVE.PCX", "5. Osada", "5. The Township" },
            { "LEVELS/016_LEVELSIX.PCX", "6. Puerto Lobos", "6. Puerto Lobos" },
            { "LEVELS/019_LEVELSEVEN.PCX", "7. Doki", "7. The Docks" },
            { "LEVELS/022_LEVELEIGHT.PCX", "8. Stocznia", "8. The Shipyards" },
            { "LEVELS/025_LEVELNINE.PCX", "9. Zatoka Piratów", "9. Pirate's Cove" },
            { "LEVELS/028_LEVELTEN.PCX", "10. Klify", "10. The Cliffs" },
            { "LEVELS/031_LEVELELEVEN.PCX", "11. Jaskinie", "11. The Caverns" },
            { "LEVELS/034_LEVELTWELVE.PCX", "12. Podwodne jaskinie", "12. Undersea Caves" },
            { "LEVELS/037_LEVELTHIRTEEN.PCX", "13. Wyspa Tygrysa", "13. Tiger Island" },
            { "LEVELS/040_LEVELFOURTEEN.PCX", "14. Świątynia", "14. The Temple" },
            { "LEVELS/043_BACK.PCX", "Powrót", "Back" },
            { "SAVE/001_PREVIOUSMENU.PCX", "Powrót", "Back" },
            { "LOAD/001_TITLE.PCX", "Wczytaj grę", "Load Game" },
            { "CHECKPOINTS/011_TITLE.PCX", "La Roca", "La Roca" },
            { "CHECKPOINTS/012_TITLE.PCX", "Mury obronne", "The Battlements" },
            { "CHECKPOINTS/013_TITLE.PCX", "Leśna ścieżka", "The Footpath" },
            { "CHECKPOINTS/014_TITLE.PCX", "Ciemny las", "The Dark Woods" },
            { "CHECKPOINTS/015_TITLE.PCX", "Osada", "The Township" },
            { "CHECKPOINTS/016_TITLE.PCX", "Puerto Lobos", "Puerto Lobos" },
            { "CHECKPOINTS/017_TITLE.PCX", "Doki", "The Docks" },
            { "CHECKPOINTS/018_TITLE.PCX", "Stocznia", "The Shipyards" },
            { "CHECKPOINTS/019_TITLE.PCX", "Zatoka Piratów", "Pirate's Cove" },
            { "CHECKPOINTS/020_TITLE.PCX", "Klify", "The Cliffs" },
            { "CHECKPOINTS/021_TITLE.PCX", "Jaskinie", "The Caverns" },
            { "CHECKPOINTS/022_TITLE.PCX", "Podwodne jaskinie", "Undersea Caves" },
            { "CHECKPOINTS/023_TITLE.PCX", "Wyspa Tygrysa", "Tiger Island" },
            { "CHECKPOINTS/024_TITLE.PCX", "Świątynia", "The Temple" },
            { "CHECKPOINTS/001_START.PCX", "Początek poziomu", "Start of the Level" },
            { "CHECKPOINTS/003_SAVEONE.PCX", "Punkt zapisu 1", "Save Point 1" },
            { "CHECKPOINTS/006_SAVETWO.PCX", "Punkt zapisu 2", "Save Point 2" },
            { "CHECKPOINTS/009_PREVIOUSMENU.PCX", "Powrót", "Back" },
            { "OPTIONS/014_TITLE.PCX", "Opcje", "Options" },
            { "OPTIONS/001_EDITPLAYERS.PCX", "Gracze", "Edit Players" },
            { "OPTIONS/003_DIFFICULTY.PCX", "Poziom trudności", "Difficulty" },
            { "OPTIONS/005_CONTROLS.PCX", "Sterowanie", "Controls" },
            { "OPTIONS/007_AUDIO.PCX", "Dźwięk", "Audio" },
            { "OPTIONS/010_DISPLAY.PCX", "Obraz", "Display" },
            { "OPTIONS/012_PREVIOUSMENU.PCX", "Powrót", "Back" },
            { "AUDIO/019_TITLE.PCX", "Dźwięk", "Audio" },
            { "AUDIO/001_SOUNDON.PCX", "Dźwięk: tak", "Sound: On" },
            { "AUDIO/002_SOUNDOFF.PCX", "Dźwięk: nie", "Sound: Off" },
            { "AUDIO/005_VOICEON.PCX", "Głosy: tak", "Voice: On" },
            { "AUDIO/006_VOICDOFF.PCX", "Głosy: nie", "Voice: Off" },
            { "AUDIO/009_AMBIENTON.PCX", "Odgłosy otoczenia: tak", "Ambient: On" },
            { "AUDIO/010_AMBIENTOFF.PCX", "Odgłosy otoczenia: nie", "Ambient: Off" },
            { "AUDIO/013_MUSICON.PCX", "Muzyka: tak", "Music: On" },
            { "AUDIO/014_MUSICOFF.PCX", "Muzyka: nie", "Music: Off" },
            { "DISPLAY/021_TITLE.PCX", "Obraz", "Display" },
            { "DISPLAY/003_FULLSCREEN_ON.PNG", "Pełny ekran: tak", "Fullscreen: On" },
            { "DISPLAY/005_FULLSCREEN_OFF.PNG", "Pełny ekran: nie", "Fullscreen: Off" },
            { "DISPLAY/007_WIDESCREEN_ON.PNG", "Panorama: tak", "Widescreen: On" },
            { "DISPLAY/009_WIDESCREEN_OFF.PNG", "Panorama: nie", "Widescreen: Off" },
            { "INGAMEMENU/MAIN/001_RETURN.PID", "Powrót do gry", "Return to Game" },
            { "INGAMEMENU/MAIN/003_CLAWICIDE.PID", "Koniec życia", "End Life" },
            { "INGAMEMENU/MAIN/005_OPTIONS.PID", "Opcje", "Options" },
            { "INGAMEMENU/MAIN/007_HELP.PID", "Pomoc", "Help" },
            { "INGAMEMENU/MAIN/009_ENDGAME.PID", "Zakończ grę", "End Game" },
            { "INGAMEMENU/MAIN/OPTIONS/005_AUDIO.PID", "Dźwięk", "Audio" },
            { "INGAMEMENU/MAIN/OPTIONS/007_PREVIOUSMENU.PID", "Powrót", "Back" },
            { "ENDGAME/005_AREYOUSURE.PID", "Na pewno zakończyć grę?", "Are You Sure?" },
            { "ENDGAME/001_YES.PID", "Tak", "Yes" },
            { "ENDGAME/003_NO.PID", "Nie", "No" },
            { "CLAWICIDE/005_AREYOUSURE.PID", "Na pewno zakończyć życie?", "Are You Sure?" },
            { "CLAWICIDE/001_YES.PID", "Tak", "Yes" },
            { "CLAWICIDE/003_NO.PID", "Nie", "No" },
        };

        uint32_t Lower(uint32_t c)
        {
            if (c >= 'A' && c <= 'Z') return c + 32;
            if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
            if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return (c % 2 == 0) ? c + 1 : c;
            if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c % 2 == 1) ? c + 1 : c;
            if (c >= 0x410 && c <= 0x42F) return c + 32;   // Cyrillic
            if (c >= 0x400 && c <= 0x40F) return c + 80;
            return c;
        }

        std::vector<uint32_t> DecodeUtf8(const std::string& s)
        {
            std::vector<uint32_t> out;
            for (size_t i = 0; i < s.size();)
            {
                unsigned char c = (unsigned char)s[i];
                uint32_t cp = c; int n = 0;
                if (c >= 0xF0) { cp = c & 0x07; n = 3; }
                else if (c >= 0xE0) { cp = c & 0x0F; n = 2; }
                else if (c >= 0xC0) { cp = c & 0x1F; n = 1; }
                ++i;
                for (int k = 0; k < n && i < s.size(); ++k, ++i) cp = (cp << 6) | ((unsigned char)s[i] & 0x3F);
                out.push_back(cp);
            }
            return out;
        }

        void EncodeUtf8(uint32_t cp, std::string& out)
        {
            if (cp < 0x80) out += (char)cp;
            else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
            else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
            else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
        }

        bool EndsWith(const std::string& s, const char* end)
        {
            size_t n = strlen(end);
            if (s.size() < n) return false;
            for (size_t i = 0; i < n; ++i)
            {
                if (toupper((unsigned char)s[s.size() - n + i]) != (unsigned char)end[i]) return false;
            }
            return true;
        }

        TTF_Font* FontOfSize(int px)
        {
            // (by font file too: it changes with the language, Options > Language)
            static std::map<std::pair<std::string, int>, TTF_Font*> s_Fonts;
            const std::string path = Lang::TextFont();
            auto it = s_Fonts.find({ path, px });
            if (it != s_Fonts.end()) return it->second;
            if (!TTF_WasInit() && TTF_Init() != 0) return nullptr;
            TTF_Font* pFont = TTF_OpenFont(path.c_str(), px);
            s_Fonts[{ path, px }] = pFont;
            return pFont;
        }
    }

    bool IsReclaw()
    {
        if (g_Reclaw < 0) g_Reclaw = PortSettings::GetInt("menu_font", 0) != 0 ? 1 : 0;
        return g_Reclaw == 1;
    }

    void SetReclaw(bool on)
    {
        g_Reclaw = on ? 1 : 0;
        PortSettings::SetInt("menu_font", g_Reclaw);
    }

    bool IsShaded()
    {
        static int s_Shaded = -1;
        if (s_Shaded < 0) s_Shaded = PortSettings::GetInt("menu_font_shadow", 0) != 0 ? 1 : 0;
        return !IsReclaw() && PortSettings::GetInt("menu_font_shadow", s_Shaded) != 0;
    }

    void SetShaded(bool on)
    {
        PortSettings::SetInt("menu_font_shadow", on ? 1 : 0);
    }

    const char* PictureText(const std::string& path, bool polish)
    {
        // The longest matching end wins (".../MAIN/014_TITLE.PCX" against
        // ".../OPTIONS/014_TITLE.PCX").
        const PictureName* pBest = nullptr;
        size_t bestLen = 0;
        for (const PictureName& p : kPictures)
        {
            size_t n = strlen(p.file);
            if (n > bestLen && EndsWith(path, p.file) && path.size() > n && path[path.size() - n - 1] == '/')
            {
                pBest = &p;
                bestLen = n;
            }
        }
        if (!pBest) return nullptr;
        if (polish) return pBest->pl;
        // Other languages: lang/<code>/menu/strings.txt (English when missing)
        return Lang::Code() == "en" ? pBest->en : Lang::Tr(pBest->pl, pBest->en);
    }

    std::string Prettify(const std::string& upperUtf8, bool polish)
    {
        std::string out, word;
        bool sentenceStart = true;
        auto flush = [&]()
        {
            if (word.empty()) return;
            std::vector<uint32_t> cps = DecodeUtf8(word);
            std::string w;
            if (word == "FPS" || word == "CRT") w = word;
            else if (word == "RECLAW") w = "ReClaw";
            else
            {
                bool capital = !polish || sentenceStart;
                for (size_t i = 0; i < cps.size(); ++i) EncodeUtf8(i == 0 && capital ? cps[i] : Lower(cps[i]), w);
            }
            out += w;
            word.clear();
            sentenceStart = false;
        };
        for (uint32_t cp : DecodeUtf8(upperUtf8))
        {
            bool letter = (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || cp >= 0xC0 || cp == '\'';
            if (letter) { EncodeUtf8(cp, word); continue; }
            flush();
            if (cp == '|' || cp == '.' || cp == '?' || cp == '!') sentenceStart = true;
            EncodeUtf8(cp, out);
        }
        flush();
        return out;
    }

    std::string ValueName(const std::string& text)
    {
        const size_t cut = text.rfind(": ");
        const std::string code = Lang::Code();
        std::string name = Prettify(cut == std::string::npos ? text : text.substr(cut + 2), code != "en" && code != "de");
        // ("Idioma: polaco", "Язык: русский" - on its own with a capital)
        if (name == "reclaw") return "ReClaw";
        if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] -= 32;
        else if (name.size() > 1 && (unsigned char)name[0] == 0xD0 && (unsigned char)name[1] >= 0xB0)
            name[1] = (char)((unsigned char)name[1] - 0x20);
        else if (name.size() > 1 && (unsigned char)name[0] == 0xD1 && (unsigned char)name[1] <= 0x8F)
        {
            name[0] = (char)0xD0;
            name[1] = (char)((unsigned char)name[1] + 0x20);
        }
        return name;
    }

    int Current() { return IsReclaw() ? 2 : IsShaded() ? 1 : 0; }

    std::shared_ptr<Image> InFont(const std::string& utf8, int look, int percent)
    {
        if (utf8.empty()) return nullptr;
        if (IsReclaw()) return Render(utf8, look, std::max(8, 30 * percent / 100));
        if (!GameFont::Covers(utf8)) return nullptr;
        const GameFont::Look looks[] = { GameFont::Look::Normal, GameFont::Look::Active, GameFont::Look::Disabled };
        GameFont::Pixels px;
        if (!GameFont::RenderPixels(utf8, looks[look >= 0 && look <= 2 ? look : 0], -1, px)) return nullptr;
        if (percent > 100) px = GameFont::Resize(px, px.w * percent / 100, px.h * percent / 100);
        else if (percent != 100) px = GameFont::Scale(px, percent);
        if (IsShaded())
            px = percent < 100 ? GameFont::WithShadow(px, 2, 2, 200) : GameFont::WithShadow(px, 3, 3, 210);
        return GameFont::ToImage(px);
    }

    std::shared_ptr<Image> Render(const std::string& utf8, int look, int sizePx)
    {
        if (!g_pApp || !g_pApp->GetRenderer()) return nullptr;

        // Made at the size it is drawn at (sharp letters at 1080p and on the
        // 3DS's small screen), placed by its size on the 640x480 menu.
        double s = g_pApp->GetWindowSize().y / 480.0;
        if (s < 0.5) s = 0.5;
        if (s > 2.5) s = 2.5;
        GameFont::Pixels px;
        if (!RenderPixels(utf8, look, sizePx, s, px)) return nullptr;

        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(px.px.data(), px.w, px.h, 32, px.w * 4, SDL_PIXELFORMAT_ABGR8888);
        if (!surface) return nullptr;
        SDL_Texture* texture = SDL_CreateTextureFromSurface(g_pApp->GetRenderer(), surface);
        SDL_FreeSurface(surface);
        if (!texture) return nullptr;
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        std::shared_ptr<Image> image(new Image(texture));
        image->SetLogicalSize((int)(px.w / s + 0.5), (int)(px.h / s + 0.5));
        return image;
    }

    bool RenderPixels(const std::string& utf8, int look, int sizePx, double s, GameFont::Pixels& px)
    {
        TTF_Font* pFont = FontOfSize(std::max(8, (int)(sizePx * s + 0.5)));
        if (!pFont) return false;

        // Lines
        std::vector<std::string> lines;
        {
            size_t start = 0, bar;
            while ((bar = utf8.find('|', start)) != std::string::npos) { lines.push_back(utf8.substr(start, bar - start)); start = bar + 1; }
            lines.push_back(utf8.substr(start));
        }
        std::vector<SDL_Surface*> surfaces;
        int textW = 0, textH = 0;
        for (const std::string& line : lines)
        {
            SDL_Surface* pLine = TTF_RenderUTF8_Blended(pFont, line.empty() ? " " : line.c_str(), SDL_Color{ 255, 255, 255, 255 });
            if (pLine)
            {
                SDL_Surface* pConv = SDL_ConvertSurfaceFormat(pLine, SDL_PIXELFORMAT_ABGR8888, 0);
                SDL_FreeSurface(pLine);
                pLine = pConv;
            }
            surfaces.push_back(pLine);
            if (pLine) { textW = std::max(textW, pLine->w); textH += pLine->h; }
        }
        if (textW == 0)
        {
            for (SDL_Surface* p : surfaces) if (p) SDL_FreeSurface(p);
            return false;
        }

        const int pad = std::max(2, (int)(3 * s + 0.5));   // room for the glow and the shadow
        const int shadow = std::max(1, (int)(2 * s + 0.5));
        const int W = textW + pad * 2, H = textH + pad * 2;
        std::vector<uint8_t> alpha(W * H, 0);
        std::vector<float> rowPos(H, 0.0f);   // 0 top .. 1 bottom of the line
        {
            int y0 = pad;
            for (SDL_Surface* p : surfaces)
            {
                if (!p) continue;
                int x0 = pad + (textW - p->w) / 2;
                SDL_LockSurface(p);
                for (int y = 0; y < p->h; ++y)
                {
                    const uint8_t* row = (const uint8_t*)p->pixels + y * p->pitch;
                    for (int x = 0; x < p->w; ++x) alpha[(y0 + y) * W + x0 + x] = row[x * 4 + 3];
                    rowPos[y0 + y] = p->h > 1 ? (float)y / (p->h - 1) : 0.0f;
                }
                SDL_UnlockSurface(p);
                y0 += p->h;
                SDL_FreeSurface(p);
            }
        }

        // Colours: top -> bottom of the letters
        struct C { float r, g, b; };
        C top, bottom;
        switch (look)
        {
            case 1: top = { 255, 255, 235 }; bottom = { 255, 196, 70 }; break;   // selected
            case 2: top = { 150, 144, 130 }; bottom = { 96, 90, 80 }; break;     // greyed out
            default: top = { 255, 226, 130 }; bottom = { 196, 120, 30 }; break;  // normal gold
        }

        px.w = W; px.h = H;
        px.px.assign(W * H, 0);
        auto blend = [&](int i, float r, float g, float b, float a)
        {
            // "over" onto what is there (premultiplied in float)
            uint32_t d = px.px[i];
            float da = ((d >> 24) & 0xFF) / 255.0f;
            float dr = (d & 0xFF), dg = ((d >> 8) & 0xFF), db = ((d >> 16) & 0xFF);
            float oa = a + da * (1 - a);
            if (oa <= 0) return;
            float orr = (r * a + dr * da * (1 - a)) / oa;
            float og = (g * a + dg * da * (1 - a)) / oa;
            float ob = (b * a + db * da * (1 - a)) / oa;
            px.px[i] = ((uint32_t)(oa * 255 + 0.5f) << 24) | ((uint32_t)(ob + 0.5f) << 16) | ((uint32_t)(og + 0.5f) << 8) | (uint32_t)(orr + 0.5f);
        };

        // Selected: a soft warm glow around the letters
        if (look == 1)
        {
            // (box blur, first along the rows, then along the columns)
            const int r = pad;
            std::vector<float> tmp(W * H, 0.0f), glow(W * H, 0.0f);
            for (int y = 0; y < H; ++y)
            {
                int sum = 0;
                for (int x = -r; x < W + r; ++x)
                {
                    int add = x + r < W && x + r >= 0 ? alpha[y * W + x + r] : 0;
                    int sub = x - r - 1 >= 0 && x - r - 1 < W ? alpha[y * W + x - r - 1] : 0;
                    sum += add - sub;
                    if (x >= 0 && x < W) tmp[y * W + x] = (float)sum / (2 * r + 1);
                }
            }
            for (int x = 0; x < W; ++x)
            {
                float sum = 0;
                for (int y = -r; y < H + r; ++y)
                {
                    float add = y + r < H && y + r >= 0 ? tmp[(y + r) * W + x] : 0;
                    float sub = y - r - 1 >= 0 && y - r - 1 < H ? tmp[(y - r - 1) * W + x] : 0;
                    sum += add - sub;
                    if (y >= 0 && y < H) glow[y * W + x] = sum / (2 * r + 1);
                }
            }
            for (int i = 0; i < W * H; ++i)
            {
                float a = glow[i] / 255.0f * 1.2f;
                if (a > 0.004f) blend(i, 255, 170, 60, std::min(0.85f, a));
            }
        }
        // Dark shadow, down and to the right
        for (int y = 0; y + shadow < H; ++y)
            for (int x = 0; x + shadow < W; ++x)
            {
                uint8_t a = alpha[y * W + x];
                if (a) blend((y + shadow) * W + x + shadow, 20, 10, 0, a / 255.0f * 0.8f);
            }
        // The letters
        for (int y = 0; y < H; ++y)
        {
            float t = rowPos[y];
            float r = top.r + (bottom.r - top.r) * t, g = top.g + (bottom.g - top.g) * t, b = top.b + (bottom.b - top.b) * t;
            for (int x = 0; x < W; ++x)
            {
                uint8_t a = alpha[y * W + x];
                if (a) blend(y * W + x, r, g, b, a / 255.0f);
            }
        }

        return true;
    }
}
