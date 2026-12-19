#include "Lang.h"

#include <algorithm>
#include <fstream>
#include <unordered_map>

#include "../GameApp/BaseGameApp.h"
#include "../Resource/ResourceCache.h"
#include "../Resource/ResourceMgr.h"

#include "../Platform/Platform.h"
#include "../Util/PortSettings.h"

namespace
{
    // The release of the game data (CLAW.REZ): its menu letters and pictures
    Lang::Language g_Language = Lang::Polish;
    std::string g_Code;                                        // empty: pl / en
    // Options > Language > interface: the port's texts in another language
    // than the game data ("" / "auto": as the data)
    std::string g_Interface;
    bool g_InterfaceRead = false;

    const std::string& InterfaceSetting()
    {
        if (!g_InterfaceRead)
        {
            g_InterfaceRead = true;
            g_Interface = PortSettings::GetString("interface_language", "auto");
            std::transform(g_Interface.begin(), g_Interface.end(), g_Interface.begin(), ::tolower);
            if (g_Interface == "auto") g_Interface.clear();
            // no separate interface choice for the Russian bootleg (same texts)
            if (g_Interface == "ru-alt" || g_Interface == "ru-bootleg") g_Interface = "ru";
        }
        return g_Interface;
    }
    std::unordered_map<std::string, std::string> g_Strings;    // English -> translation
    std::string g_StringsFor;                                  // code g_Strings was loaded for
    bool g_StringsLoaded = false;

    std::string Trim(const std::string& s)
    {
        size_t start = s.compare(0, 3, "\xef\xbb\xbf") == 0 ? 3 : 0;   // UTF-8 BOM
        size_t a = s.find_first_not_of(" \t\r", start);
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r");
        return s.substr(a, b - a + 1);
    }

    // "text" keeps its spaces at the ends; \n is a new line.
    std::string Unescape(std::string s)
    {
        if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
        std::string out;
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'n') { out += '\n'; ++i; }
            else out += s[i];
        }
        return out;
    }

    void LoadStrings()
    {
        std::string code = Lang::Code();
        if (g_StringsLoaded && g_StringsFor == code) return;
        g_StringsLoaded = true;
        g_StringsFor = code;
        g_Strings.clear();
#ifndef __EMSCRIPTEN__
        // The player's folder first, then the files bundled with the port.
        const std::string files[] = {
            Platform::LangDir(code) + "menu/strings.txt",
            Platform::BundlePath("lang/" + code + "/menu/strings.txt"),
        };
        for (const std::string& file : files)
        {
            std::ifstream in(file);
            if (!in.good()) continue;
            std::string line;
            while (std::getline(in, line))
            {
                std::string t = Trim(line);
                if (t.empty() || t[0] == '#') continue;
                // a "quoted" key may have " = " in it: the key ends at its quote
                size_t from = 0;
                if (t[0] == '"')
                {
                    size_t q = t.find("\" = ", 1);
                    if (q != std::string::npos) from = q + 1;
                }
                size_t eq = t.find(" = ", from);
                if (eq == std::string::npos) continue;
                std::string key = Unescape(Trim(t.substr(0, eq)));
                std::string value = Unescape(Trim(t.substr(eq + 3)));
                if (!key.empty() && !value.empty() && !g_Strings.count(key)) g_Strings[key] = value;
            }
            LOG("Language: texts from " + file);
        }
#endif
    }
}

namespace Lang
{
    Language Get() { return Code() == "pl" ? Polish : English; }
    void Set(Language language) { g_Language = language; g_Code.clear(); g_StringsLoaded = false; }

    std::string DataCode()
    {
        if (!g_Code.empty()) return g_Code;
        return g_Language == Polish ? "pl" : "en";
    }

    std::string Code()
    {
        const std::string& ui = InterfaceSetting();
        return ui.empty() ? DataCode() : ui;
    }

    bool Mismatch() { return Code() != DataCode(); }

    std::string InterfaceChoice()
    {
        const std::string& ui = InterfaceSetting();
        return ui.empty() ? "auto" : ui;
    }

    void SetInterface(const std::string& code)
    {
        std::string c = code;
        std::transform(c.begin(), c.end(), c.begin(), ::tolower);
        PortSettings::SetString("interface_language", c.empty() ? "auto" : c);
        g_Interface = c == "auto" ? std::string() : c;
        g_InterfaceRead = true;
        g_StringsLoaded = false;
        LOG("Language: interface " + InterfaceChoice() + " (game data " + DataCode() + ")");
    }

    bool HasTexts(const std::string& code)
    {
        if (code == "pl" || code == "en") return true;
#ifndef __EMSCRIPTEN__
        return std::ifstream(Platform::LangDir(code) + "menu/strings.txt").good() ||
               std::ifstream(Platform::BundlePath("lang/" + code + "/menu/strings.txt")).good();
#else
        return false;
#endif
    }

    const char* Tr(const char* polish, const char* english)
    {
        LoadStrings();
        if (!g_Strings.empty())
        {
            auto it = g_Strings.find(english);
            if (it != g_Strings.end()) return it->second.c_str();
        }
        return Code() == "pl" ? polish : english;
    }

    std::string TextFont()
    {
        const std::string code = Code();
        if (code == "ru" || code == "ru-bootleg" || code == "uk" || code == "bg" || code == "sr" || code == "be")
        {
            const std::string droid = Platform::BundlePath("subtitles.ttf");
            if (std::ifstream(droid).good()) return droid;
        }
        return Platform::SplashFont();
    }

    void Detect(const std::string& config)
    {
        std::string value = config;
        std::transform(value.begin(), value.end(), value.begin(), ::tolower);
        g_Code.clear();
        g_StringsLoaded = false;   // read lang/<code>/menu/strings.txt again
        if (value == "pl" || value == "polish" || value == "polski")
        {
            g_Language = Polish;
            LOG("Language: Polish (config)");
            return;
        }
        if (value == "en" || value == "english")
        {
            g_Language = English;
            LOG("Language: English (config)");
            return;
        }

        // Another translation (lang/<code>/): English texts as the base.
        if (value.size() >= 2 && value.size() <= 5 && value != "auto" &&
            value.find_first_not_of("abcdefghijklmnopqrstuvwxyz-_") == std::string::npos)
        {
            g_Language = English;
            g_Code = value;
            LOG("Language: " + value + " (config, English base)");
            return;
        }

        // "auto": the release of the game data. The folder (data/pl/,
        // data/en/) says it; otherwise the menu picture "DIFFICULTY" does
        // (Polish "POZIOM TRUDNOSCI" is 363 px wide, English 220).
        const std::string rez = g_pApp ? g_pApp->GetGameConfig()->rezArchive : std::string();
        std::string lower = rez;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        if (lower.find("/pl/") != std::string::npos) { g_Language = Polish; LOG("Language: Polish (data/pl)"); return; }
        if (lower.find("/en/") != std::string::npos) { g_Language = English; LOG("Language: English (data/en)"); return; }
        if (lower.find("/ru-bootleg/") != std::string::npos || lower.find("/ru-alt/") != std::string::npos) { g_Language = English; g_Code = "ru-bootleg"; LOG("Language: Russian Bootleg (data/ru-bootleg)"); return; }
        if (lower.find("/ru/") != std::string::npos) { g_Language = English; g_Code = "ru"; LOG("Language: Russian (data/ru)"); return; }
        if (g_pApp && g_pApp->GetResourceMgr())
        {
            Resource res("/STATES/MENU/IMAGES/MAIN/OPTIONS/003_DIFFICULTY.PCX");
            shared_ptr<ResourceHandle> h = g_pApp->GetResourceMgr()->VGetHandle(&res);
            if (h && h->GetDataBuffer() && h->GetSize() > 12)
            {
                const unsigned char* d = (const unsigned char*)h->GetDataBuffer();
                int w = (d[8] | (d[9] << 8)) - (d[4] | (d[5] << 8)) + 1;   // PCX header, little-endian
                if (w == 363) { g_Language = Polish; LOG_WARNING("Language: Polish (menu pictures of the Polish release)"); return; }
                // German release: 400-pixel menu pictures ("SCHWIERIGKEIT")
                if (w == 400) { g_Language = English; g_Code = "de"; LOG_WARNING("Language: German (menu pictures of the German release)"); return; }
                // Russian release (Russobit-M): every button 300 pixels wide ("СЛОЖНОСТЬ")
                if (w == 300) { g_Language = English; g_Code = "ru"; LOG_WARNING("Language: Russian (menu pictures of the Russobit-M release)"); return; }
                // Russian bootleg (Crazy Hook package): the English sizes,
                // but another picture: "ОДИНОЧНАЯ ИГРА" is a 2259-byte file
                // (the English "SINGLE PLAYER" 5534)
                if (w == 220)
                {
                    Resource sp("/STATES/MENU/IMAGES/MAIN/001_SINGLEPLAYER.PCX");
                    shared_ptr<ResourceHandle> s = g_pApp->GetResourceMgr()->VGetHandle(&sp);
                    if (s && s->GetSize() == 2259)
                    {
                        g_Language = English; g_Code = "ru-bootleg";
                        LOG_WARNING("Language: Russian Bootleg (menu pictures of the Crazy Hook package)");
                        return;
                    }
                    g_Language = English;
                    LOG_WARNING("Language: English (menu pictures of the English release)");
                    return;
                }
            }
        }
        // Neither the Polish nor the English menu pictures: another release
        // (German, Italian...), so English is the better base.
        g_Language = English;
        LOG_WARNING("Language: English (default, release not identified)");
    }
}
