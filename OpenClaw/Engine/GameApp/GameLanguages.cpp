#include "GameLanguages.h"

#include <algorithm>
#include <cctype>
#include <dirent.h>
#include <sys/stat.h>

#include <tinyxml.h>

#include "BaseGameApp.h"
#include "../Platform/Platform.h"
#include "../Race/RaceUi.h"
#include "../Resource/GameDataCheck.h"
#include "../Resource/ResourceDirectory.h"
#include "../UserInterface/Lang.h"
#include "../UserInterface/GameFont.h"
#include "../UserInterface/Subtitles.h"
#include "../Util/PortSettings.h"
#include "../Video/Native/MoviePlayer.h"

namespace
{
    std::vector<GameLanguages::Entry> g_Languages;
    std::string g_Current;
    std::string g_ConfigPath;

    std::string Lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        return s;
    }

    bool IsDir(const std::string& p)
    {
        struct stat st;
        return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    }

    bool IsFile(const std::string& p)
    {
        struct stat st;
        return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
    }

    // The game data inside a language folder: CLAW.REZ (any case), Assets, or
    // its contents (CLAW/, GAME/, LEVEL1/...) put straight there. A CLAW.REZ
    // that is not the game's data does not hide the unpacked files.
    std::string FindData(const std::string& dir)
    {
        std::string rez, assets;
        DIR* d = opendir(dir.c_str());
        if (!d) return "";
        while (struct dirent* e = readdir(d))
        {
            std::string name = e->d_name;
            std::string low = Lower(name);
            if (low == "claw.rez" && IsFile(dir + name)) { if (GameDataCheck::GoodRez(dir + name)) rez = dir + name; }
            else if (low == "assets" && ResourceDirectory::LooksLikeAssetsFolder(dir + name)) assets = dir + name;
        }
        closedir(d);
        if (!rez.empty()) return rez;
        if (!assets.empty()) return assets;
        return ResourceDirectory::LooksLikeAssetsFolder(dir) ? dir : "";
    }

}

namespace GameLanguages
{
    // "ru-alt" (the earlier name of the Russian bootleg) -> "ru-bootleg": old
    // folders (data/ru-alt/, movies/RU-ALT/) and saved settings still work
    std::string Canon(const std::string& code)
    {
        std::string c = Lower(code);
        return c == "ru-alt" ? "ru-bootleg" : c;
    }
}

namespace
{
    bool SaveChoice(const std::string& code)
    {
        if (g_ConfigPath.empty()) return false;
        TiXmlDocument doc(g_ConfigPath.c_str());
        if (!doc.LoadFile()) return false;
        TiXmlElement* root = doc.RootElement();
        if (!root) return false;
        TiXmlElement* assets = root->FirstChildElement("Assets");
        if (!assets)
        {
            assets = new TiXmlElement("Assets");
            root->LinkEndChild(assets);
        }
        TiXmlElement* lang = assets->FirstChildElement("Language");
        if (!lang)
        {
            lang = new TiXmlElement("Language");
            assets->LinkEndChild(lang);
        }
        lang->Clear();
        lang->LinkEndChild(new TiXmlText(code.c_str()));
        bool ok = doc.SaveFile();
        LOG(std::string("Language ") + code + (ok ? " saved to " : " NOT saved to ") + g_ConfigPath);
        return ok;
    }
}

namespace GameLanguages
{
    void Setup(GameOptions* pOptions, const std::string& configPath)
    {
        g_Languages.clear();
        g_Current.clear();
        g_ConfigPath = configPath;
#ifndef __EMSCRIPTEN__
        const std::string base = Platform::GameDir();
        if (DIR* d = opendir(base.c_str()))
        {
            while (struct dirent* e = readdir(d))
            {
                std::string name = e->d_name;
                if (name.empty() || name[0] == '.') continue;
                std::string dir = base + name + "/";
                // (Sounds/ has a CLAW/ folder too, but it is not a language)
                if (!IsDir(dir) || Lower(name) == "assets" || Lower(name) == "sounds") continue;
                std::string data = FindData(dir);
                if (!data.empty()) g_Languages.push_back(Entry{ GameLanguages::Canon(name), data });
            }
            closedir(d);
        }
        std::sort(g_Languages.begin(), g_Languages.end(),
                  [](const Entry& a, const Entry& b) { return a.code < b.code; });
#endif
        if (g_Languages.empty() || !pOptions)
        {
            LOG("Languages: no data/<language>/ folders, using the data as found");
            // The saved language may come from a data/<language>/ folder that is
            // gone: these releases are told by their menu pictures (Lang::Detect)
            if (pOptions)
            {
                const std::string saved = Canon(pOptions->language);
                for (const char* known : { "pl", "en", "de", "ru", "ru-bootleg" })
                    if (saved == known) { pOptions->language.clear(); break; }
            }
            return;
        }

        std::string wanted = Canon(pOptions->language);
        const Entry* pick = nullptr;
        for (const Entry& e : g_Languages) if (e.code == wanted) pick = &e;
        if (!pick) for (const Entry& e : g_Languages) if (e.code == "en") pick = &e;
        if (!pick) pick = &g_Languages[0];

        g_Current = pick->code;
        pOptions->assetsFolder = "";
        pOptions->rezArchive = pick->data;
        std::string list;
        for (const Entry& e : g_Languages) list += (list.empty() ? "" : ", ") + e.code;
        LOG("Languages: " + list + " - playing " + g_Current + " (" + pick->data + ")");

        // Remember the language, so it stays the same on the next start.
        if (wanted != g_Current)
        {
            pOptions->language = g_Current;
            SaveChoice(g_Current);
        }
    }

    const std::vector<Entry>& Available() { return g_Languages; }
    const std::string& Current() { return g_Current; }
    bool CanChoose() { return g_Languages.size() > 1; }

    std::string DisplayName(const std::string& code)
    {
        static const char* kNames[][2] = {
            { "pl", "Polski" }, { "en", "English" }, { "de", "Deutsch" }, { "fr", "Français" },
            { "es", "Español" }, { "it", "Italiano" }, { "cs", "Čeština" }, { "sk", "Slovenčina" },
            { "hu", "Magyar" }, { "nl", "Nederlands" }, { "pt", "Português" }, { "sv", "Svenska" },
            { "fi", "Suomi" }, { "da", "Dansk" }, { "no", "Norsk" }, { "ru", "Русский" },
            { "jp", "Japan (English)" }, { "ja", "Japan (English)" },
            { "ru-bootleg", "Russian Bootleg" },
        };
        for (const auto& n : kNames) if (code == n[0]) return n[1];
        std::string up = code;
        std::transform(up.begin(), up.end(), up.begin(), [](unsigned char c) { return (char)std::toupper(c); });
        return up;
    }

    void RunMenu()
    {
        if (!g_pApp || g_Languages.empty()) return;
        SDL_Renderer* r = g_pApp->GetRenderer();
        // The language that will be used on the next start (may differ from
        // the one being played after an earlier change).
        std::string chosen = g_pApp->GetGameConfig() ? Lower(g_pApp->GetGameConfig()->language) : g_Current;
        if (chosen.empty()) chosen = g_Current;

        RaceUi::ListScreen s;
        s.title = Lang::Tr("Język", "Language");
        for (size_t i = 0; i < g_Languages.size(); ++i)
        {
            const std::string& code = g_Languages[i].code;
            std::string item = DisplayName(code);
            if (code == chosen) item = "> " + item + " <";
            s.items.push_back(item);
            if (code == chosen) s.selected = (int)i;
        }
        s.footer.push_back(Lang::Tr("Gra uruchomi się w wybranym języku przy następnym starcie.",
                                    "The game starts in the chosen language next time."));
        s.footer.push_back(std::string(Platform::BackButtonName()) + Lang::Tr(" - wróć", " - back"));
        int choice = RaceUi::Run(r, s);
        if (choice < 0 || choice >= (int)g_Languages.size()) return;
        const std::string& code = g_Languages[choice].code;
        if (code == chosen) return;

        if (g_pApp->GetGameConfig()) g_pApp->GetGameConfig()->language = code;
        bool saved = SaveChoice(code);
        if (code == g_Current)
        {
            RaceUi::ShowMessage(r, DisplayName(code),
                { Lang::Tr("Zostaje obecny język.", "The current language stays.") });
            return;
        }
        std::vector<std::string> lines = {
            Lang::Tr("Język zmieni się po ponownym uruchomieniu gry.",
                     "The language changes when you restart the game."),
        };
        if (!saved) lines.push_back(Lang::Tr("Nie udało się zapisać config.xml!", "Could not write config.xml!"));
        RaceUi::ShowMessage(r, DisplayName(code), lines);
    }

    void Choose(const std::string& code)
    {
        if (!g_pApp) return;
        if (g_pApp->GetGameConfig()) g_pApp->GetGameConfig()->language = code;
        SaveChoice(code);
    }

    // ---------------------------------------------------- subtitles / movies
    namespace
    {
        // Languages the menus know (texts on the Language page)
        const char* kKnownCodes[] = { "pl", "en", "de", "fr", "es", "it", "pt", "ru", "ru-bootleg", "jp" };

        bool HasChild(const std::string& dir, const std::string& lowerName, bool wantDir)
        {
            DIR* d = opendir(dir.c_str());
            if (!d) return false;
            bool found = false;
            while (struct dirent* e = readdir(d))
            {
                if (Lower(e->d_name) != lowerName) continue;
                std::string p = dir + e->d_name;
                if (wantDir ? IsDir(p) : IsFile(p)) { found = true; break; }
            }
            closedir(d);
            return found;
        }

        // movies/ next to the game has movie_XX_<code>.srt
        bool HasMovieSubtitles(const std::string& code)
        {
            DIR* d = opendir(Platform::MoviesDir().c_str());
            if (!d) return false;
            bool found = false;
            const std::string end = "_" + code + ".srt";
            while (struct dirent* e = readdir(d))
            {
                std::string n = Lower(e->d_name);
                if (n.size() > end.size() && n.compare(n.size() - end.size(), end.size(), end) == 0) { found = true; break; }
            }
            closedir(d);
            return found;
        }

        bool HasSubtitles(const std::string& code)
        {
#ifndef __EMSCRIPTEN__
            if (IsDir(Platform::LangDir(code) + "subtitles")) return true;
            if (IsDir(Platform::BundlePath("lang/" + code + "/subtitles"))) return true;
            return HasMovieSubtitles(code);
#else
            return false;
#endif
        }

        // data/<code>/ of a language entry (the folder of its CLAW.REZ / Assets)
        std::string EntryFolder(const Entry& e)
        {
            std::string p = e.data;
            if (!p.empty() && p.back() == '/') return p;   // (unpacked straight into it)
            while (!p.empty() && p.back() == '/') p.pop_back();
            size_t slash = p.find_last_of('/');
            return slash == std::string::npos ? std::string() : p.substr(0, slash + 1);
        }

        bool HasMovies(const std::string& code)
        {
#ifndef __EMSCRIPTEN__
            for (const Entry& e : g_Languages)
            {
                if (e.code != code) continue;
                std::string dir = EntryFolder(e);
                if (HasChild(dir, "claw.fec", false) || HasChild(dir, "movies", true)) return true;
            }
            // movies/<code>/ in any letter case (movies/PL/, movies/RU-BOOTLEG/,
            // also the old movies/RU-ALT/)
            return HasChild(Platform::MoviesDir(), code, true) ||
                   (code == "ru-bootleg" && HasChild(Platform::MoviesDir(), "ru-alt", true));
#else
            return false;
#endif
        }

        std::string SettingKey(const std::string& setting)
        {
            return setting == "subtitles" ? "subtitle_language" : "movie_language";
        }
    }

    std::vector<std::string> Choices(const std::string& setting)
    {
        std::vector<std::string> out;
        if (setting == "game")
        {
            for (const Entry& e : g_Languages) out.push_back(e.code);
            if (out.empty()) out.push_back(Lang::DataCode());
            return out;
        }
        out.push_back("auto");
        std::vector<std::string> codes(std::begin(kKnownCodes), std::end(kKnownCodes));
        if (setting == "interface")
        {
            // the port's texts: every language with lang/<code>/menu/strings.txt
            // the Russian bootleg looks the same as Russian there: not offered
            for (const std::string& c : codes) if (c != "ru-bootleg" && Lang::HasTexts(c)) out.push_back(c);
            return out;
        }
        for (const Entry& e : g_Languages)
            if (std::find(codes.begin(), codes.end(), e.code) == codes.end()) codes.push_back(e.code);
        for (const std::string& c : codes)
        {
            if (setting == "subtitles" ? HasSubtitles(c) : HasMovies(c)) out.push_back(c);
        }
        return out;
    }

    std::string Choice(const std::string& setting)
    {
        if (setting == "game")
        {
            std::string chosen = g_pApp && g_pApp->GetGameConfig() ? Lower(g_pApp->GetGameConfig()->language) : g_Current;
            if (chosen.empty() || chosen == "auto") chosen = g_Current.empty() ? Lang::DataCode() : g_Current;
            return chosen;
        }
        if (setting == "interface") return Lang::InterfaceChoice();
        std::string c = Canon(PortSettings::GetString(SettingKey(setting), "auto"));
        // a language whose files are gone: as the game again
        std::vector<std::string> all = Choices(setting);
        if (std::find(all.begin(), all.end(), c) == all.end()) c = "auto";
        return c;
    }

    // "Rosyjski", "Russian"... in the language of the menus: the end of the
    // Language page's own texts (translated in lang/<code>/menu/strings.txt),
    // so the list is written in one font whatever the letters.
    std::string ChoiceName(const std::string& code)
    {
        static const char* kTexts[][3] = {
            { "auto", "JĘZYK FILMÓW: JAK GRA", "MOVIE LANGUAGE: AS THE GAME" },
            { "pl", "JĘZYK FILMÓW: POLSKI", "MOVIE LANGUAGE: POLISH" },
            { "en", "JĘZYK FILMÓW: ANGIELSKI", "MOVIE LANGUAGE: ENGLISH" },
            { "de", "JĘZYK FILMÓW: NIEMIECKI", "MOVIE LANGUAGE: GERMAN" },
            { "fr", "JĘZYK FILMÓW: FRANCUSKI", "MOVIE LANGUAGE: FRENCH" },
            { "es", "JĘZYK FILMÓW: HISZPAŃSKI", "MOVIE LANGUAGE: SPANISH" },
            { "it", "JĘZYK FILMÓW: WŁOSKI", "MOVIE LANGUAGE: ITALIAN" },
            { "pt", "JĘZYK FILMÓW: PORTUGALSKI", "MOVIE LANGUAGE: PORTUGUESE" },
            { "ru", "JĘZYK FILMÓW: ROSYJSKI", "MOVIE LANGUAGE: RUSSIAN" },
            { "ru-bootleg", "JĘZYK FILMÓW: ROSYJSKI BOOTLEG", "MOVIE LANGUAGE: RUSSIAN BOOTLEG" },
            { "jp", "JĘZYK FILMÓW: JAPOŃSKI", "MOVIE LANGUAGE: JAPANESE" },
        };
        for (const auto& t : kTexts)
        {
            if (code != t[0]) continue;
            return MenuFont::ValueName(Lang::Tr(t[1], t[2]));
        }
        return DisplayName(code);
    }

    std::string Pick(const std::string& setting)
    {
        const std::vector<std::string> all = Choices(setting);
        if (!g_pApp || all.empty()) return "";
        const std::string cur = Choice(setting);
        RaceUi::ListScreen s;
        s.title = setting == "interface" ? Lang::Tr("Język interfejsu", "Interface language")
                : setting == "subtitles" ? Lang::Tr("Język napisów", "Subtitle language")
                : setting == "movies" ? Lang::Tr("Język filmów", "Movie language")
                : Lang::Tr("Język gry", "Game language");
        for (size_t i = 0; i < all.size(); ++i)
        {
            const std::string name = ChoiceName(all[i]);
            s.items.push_back(all[i] == cur ? "> " + name + " <" : name);
            if (all[i] == cur) s.selected = (int)i;
        }
        s.footer.push_back(std::string(Platform::BackButtonName()) + Lang::Tr(" - wróć", " - back"));
        const int choice = RaceUi::Run(g_pApp->GetRenderer(), s);
        if (choice < 0 || choice >= (int)all.size() || all[choice] == cur) return "";
        return all[choice];
    }

    void Set(const std::string& setting, const std::string& next)
    {
        LOG("Language page: " + setting + " " + Choice(setting) + " -> " + next);
        if (setting == "game")
        {
            if (!SwitchNow(next)) Choose(next);   // (could not open it: on the next start)
            return;
        }
        if (setting == "interface")
        {
            Lang::SetInterface(next);
            Subtitles::LanguageChanged();   // (subtitles "as the game" follow the texts)
            return;
        }
        PortSettings::SetString(SettingKey(setting), next);
        if (setting == "subtitles") Subtitles::LanguageChanged();
        else MoviePlayer::LanguageChanged();
    }

    bool SwitchNow(const std::string& code)
    {
        if (!g_pApp) return false;
        const Entry* pick = nullptr;
        for (const Entry& e : g_Languages) if (e.code == code) pick = &e;
        if (!pick) return false;
        if (code == g_Current) { Choose(code); return true; }
        // the language first (the port's texts are picked from it)
        const std::string before = g_pApp->GetGameConfig() ? g_pApp->GetGameConfig()->language : std::string();
        if (g_pApp->GetGameConfig()) g_pApp->GetGameConfig()->language = code;
        if (!g_pApp->SwitchGameData(pick->data))
        {
            if (g_pApp->GetGameConfig()) g_pApp->GetGameConfig()->language = before;
            return false;
        }
        g_Current = code;
        SaveChoice(code);
        MoviePlayer::LanguageChanged();
        LOG("Languages: now playing " + code + " (" + pick->data + ")");
        return true;
    }

    std::string SubtitleLanguage()
    {
        std::string c = Canon(PortSettings::GetString("subtitle_language", "auto"));
        return (c.empty() || c == "auto") ? Lang::Code() : c;
    }

    std::string MovieLanguage()
    {
        std::string c = Canon(PortSettings::GetString("movie_language", "auto"));
        return (c.empty() || c == "auto") ? std::string() : c;
    }

    std::string MovieDataFolder()
    {
        const std::string code = MovieLanguage();
        if (code.empty()) return "";
        for (const Entry& e : g_Languages)
            if (e.code == code) return EntryFolder(e);
        return "";
    }
}
