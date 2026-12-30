#ifdef RECLAW_CONSOLE_UPDATES
#ifndef RECLAW_BUILD_EPOCH
#define RECLAW_BUILD_EPOCH 0
#endif
#include "ConsoleUpdates.h"
#include "RaceUi.h"
#include "RaceNet.h"
#include "../Platform/Platform.h"
#include "../UserInterface/Lang.h"
#include "UpdateRoots.h"
#include <curl/curl.h>
#include "UpdateRelease.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <memory>
#include <sys/stat.h>
#ifdef __3DS__
#include <3ds.h>
#endif
#if defined(__3DS__) || defined(__SWITCH__) || defined(__WIIU__) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_UPDATER_MBEDTLS
#include <mbedtls/md.h>
#else
#include <openssl/evp.h>
#endif

namespace
{
    using std::string;
    using Lang::Tr;
    using UpdateRelease::Package;
    using UpdateRelease::Select;

    struct Output
    {
        string json;
        string error;
        FILE* file = nullptr;
        size_t total = 0, limit = 1024 * 1024;
        static size_t Write(char* data, size_t size, size_t count, void* context)
        {
            auto& out = *static_cast<Output*>(context);
            const size_t n = size * count;
            if (n > out.limit - out.total) return 0;
            if (out.file)
            {
                if (fwrite(data, 1, n, out.file) != n) return 0;
            }
            else out.json.append(data, n);
            out.total += n;
            return n;
        }
    };

    // Drive the transfer from the existing event loop. Leaving it cancels the request.
    enum TransferResult { Failed = 10, Done, Cancelled };
    TransferResult Fetch(SDL_Renderer* renderer, const string& url, Output& out)
    {
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> easy(curl_easy_init(), curl_easy_cleanup);
        std::unique_ptr<CURLM, decltype(&curl_multi_cleanup)> multi(curl_multi_init(), curl_multi_cleanup);
        CURL* h = easy.get();
        if (!h || !multi) return Failed;
#if LIBCURL_VERSION_NUM >= 0x074D00
        curl_blob roots{const_cast<char*>(kRoots), sizeof(kRoots) - 1, CURL_BLOB_NOCOPY};
        if (curl_easy_setopt(h, CURLOPT_CAINFO_BLOB, &roots)) return Failed;
#else
        // Older SDK curl versions require a PEM file rather than an in-memory blob.
        const string caPath = Platform::RootDir() + "update-ca.pem";
        struct RootGuard { string path; ~RootGuard() { std::remove(path.c_str()); } } rootGuard{caPath};
        FILE* ca = fopen(caPath.c_str(), "wb");
        if (!ca) return Failed;
        bool caOk = fwrite(kRoots, 1, sizeof(kRoots) - 1, ca) == sizeof(kRoots) - 1;
        if (fclose(ca) != 0 || !caOk || curl_easy_setopt(h, CURLOPT_CAINFO, caPath.c_str())) return Failed;
#endif
#if LIBCURL_VERSION_NUM >= 0x075500
        if (curl_easy_setopt(h, CURLOPT_PROTOCOLS_STR, "https") || curl_easy_setopt(h, CURLOPT_REDIR_PROTOCOLS_STR, "https")) return Failed;
#else
        if (curl_easy_setopt(h, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS) || curl_easy_setopt(h, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS)) return Failed;
#endif
        if (curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 1L) ||
            curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, 2L) ||
            curl_easy_setopt(h, CURLOPT_URL, url.c_str()) ||
            curl_easy_setopt(h, CURLOPT_USERAGENT, "ReClaw-Updater/1") ||
            curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L) ||
            curl_easy_setopt(h, CURLOPT_MAXREDIRS, 5L) ||
            curl_easy_setopt(h, CURLOPT_FAILONERROR, 1L) ||
            curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, out.file ? 20L : 5L) ||
            curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 128L) ||
            curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, 40L) ||
            curl_easy_setopt(h, CURLOPT_TIMEOUT, out.file ? 1800L : 12L) ||
            curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, Output::Write) ||
            curl_easy_setopt(h, CURLOPT_WRITEDATA, &out) ||
            curl_multi_add_handle(multi.get(), h) != CURLM_OK) return Failed;

        RaceUi::ListScreen screen;
        screen.title = Tr("Aktualizacje gry", "Game updates");
        screen.items = { Tr("Anuluj", "Cancel") };
        screen.tick = [&](RaceUi::ListScreen& s) -> int {
            int active = 0;
            if (curl_multi_perform(multi.get(), &active) != CURLM_OK) return Failed;
            s.footer = { out.file ? std::to_string(out.total * 100ULL / out.limit) + "%" :
                                    Tr("Sprawdzam wydania...", "Checking releases...") };
            if (active) return -2;
            int left = 0;
            CURLMsg* msg = curl_multi_info_read(multi.get(), &left);
            long status = 0;
            curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
            if (msg && msg->msg == CURLMSG_DONE)
                out.error = "HTTP " + std::to_string(status) + " / curl " + std::to_string(int(msg->data.result));
            return msg && msg->msg == CURLMSG_DONE && msg->data.result == CURLE_OK && status == 200 ? Done : Failed;
        };
        int result = RaceUi::Run(renderer, screen);
        curl_multi_remove_handle(multi.get(), h);
        return result == Done ? Done : result == Failed ? Failed : Cancelled;
    }

    bool Matches(const string& path, const Package& pkg)
    {
        std::unique_ptr<FILE, decltype(&fclose)> f(fopen(path.c_str(), "rb"), fclose);
        if (!f) return false;
        unsigned char buf[4096], sum[32];
#ifdef RECLAW_UPDATER_MBEDTLS
        mbedtls_md_context_t ctx;
        mbedtls_md_init(&ctx);
        bool ok = !mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) &&
                  !mbedtls_md_starts(&ctx);
#else
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        bool ok = ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1;
#endif
        size_t total = 0;
        while (ok && total <= pkg.bytes)
        {
            size_t n = fread(buf, 1, sizeof(buf), f.get());
            if (!n) break;
            total += n;
#ifdef RECLAW_UPDATER_MBEDTLS
            ok = !mbedtls_md_update(&ctx, buf, n);
#else
            ok = EVP_DigestUpdate(ctx, buf, n) == 1;
#endif
        }
#ifdef RECLAW_UPDATER_MBEDTLS
        ok = ok && !mbedtls_md_finish(&ctx, sum);
        mbedtls_md_free(&ctx);
#else
        ok = ok && EVP_DigestFinal_ex(ctx, sum, nullptr) == 1;
        EVP_MD_CTX_free(ctx);
#endif
        if (!ok || total != pkg.bytes || ferror(f.get())) return false;
        const char* hex = "0123456789abcdef";
        for (size_t i = 0; i < sizeof(sum); ++i)
            if (pkg.hash[i*2] != hex[sum[i] >> 4] || pkg.hash[i*2+1] != hex[sum[i] & 15]) return false;
        return true;
    }

    bool Exists(const string& path)
    {
        struct stat st;
        return stat(path.c_str(), &st) == 0;
    }

    bool Commit(const string& path, const string& part)
    {
        const string backup = path + ".bak";
        const bool old = Exists(path);
        if (old)
        {
            if (Exists(backup) && std::remove(backup.c_str())) return false;
            if (std::rename(path.c_str(), backup.c_str())) return false;
        }
        if (!std::rename(part.c_str(), path.c_str())) return true;
        if (old) std::rename(backup.c_str(), path.c_str());
        return false;
    }
}

void ConsoleUpdates::CheckOnStartup(SDL_Renderer* renderer)
{
    RaceUi::ListScreen menu;
    menu.title = Tr("Aktualizacje gry", "Game updates");
    Package pkg;
#ifdef __3DS__
    const bool direct = envIsHomebrew();
    pkg.name = direct ? "reclaw-3ds.3dsx" : "reclaw-3ds.cia";
    pkg.path = Platform::RootDir() + (direct ? "reclaw.3dsx" : "reclaw.cia");
#elif defined(__SWITCH__)
    pkg.name = "reclaw-switch.nro";
    pkg.path = Platform::RootDir() + "reclaw.nro";
#elif defined(RECLAW_WII)
    pkg.name = "reclaw-wii.dol";
    pkg.path = Platform::RootDir() + "boot.dol";
#elif defined(RECLAW_PSP)
    pkg.name = "reclaw-psp.zip";
    pkg.path = Platform::RootDir() + "reclaw-update.zip";
#elif defined(__WIIU__)
    pkg.name = "reclaw-wiiu.wuhb";
    pkg.path = "fs:/vol/external01/wiiu/apps/reclaw.wuhb";
#else
    pkg.name = "reclaw-vita.vpk";
    pkg.path = Platform::RootDir() + "reclaw.vpk";
#endif
    auto notice = [&](const string& text) { RaceUi::ShowMessage(renderer, menu.title, { text }); };
    if (!RaceNet::InitializeNetwork() || curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
        return;
    struct CurlGuard { ~CurlGuard() { curl_global_cleanup(); } } guard;
    {
        Output metadata;
        TransferResult metadataResult = Fetch(renderer, "https://api.github.com/repos/eHerbaciarz/reclaw-engine/releases?per_page=10", metadata);
        if (metadataResult == Cancelled) return;
        if (metadataResult != Done) return;
        if (!Select(metadata.json, pkg, RECLAW_BUILD_EPOCH)) return;
        if (Matches(pkg.path, pkg)) return;
#ifndef __3DS__
        const bool direct =
#if defined(__SWITCH__) || defined(__WIIU__) || defined(RECLAW_WII)
            true;
#else
            false;
#endif
#endif
        menu.title = pkg.tag + "   " + std::to_string(pkg.bytes / 1024) + " KiB";
        menu.items = { direct ? Tr("Zainstaluj aktualizacj\u0119", "Install update") :
                                Tr("Zainstaluj aktualizacj\u0119 (pobierz pakiet)", "Install update (download package)"),
                      Tr("Pomi\u0144", "Skip") };
        menu.selected = 0;
        menu.footer = { pkg.path, Tr("Wydanie mo\u017ce zmieni\u0107 tryby gry.", "Game modes may differ in this release.") };
        if (RaceUi::Run(renderer, menu) != 0) return;
        string part = pkg.path + ".part";
        Output out;
        out.limit = pkg.bytes;
        out.file = fopen(part.c_str(), "wb");
        if (!out.file) return notice(Tr("Nie mo\u017cna zapisa\u0107 pliku.", "Cannot write file."));
        TransferResult downloadResult = Fetch(renderer, pkg.url, out);
        bool closed = fclose(out.file) == 0;
        if (downloadResult != Done || !closed || !Matches(part, pkg))
        {
            std::remove(part.c_str());
            if (downloadResult != Cancelled) RaceUi::ShowMessage(renderer, menu.title, {
                Tr("B\u0142\u0105d pobierania lub SHA-256.", "Download or SHA-256 failed."), out.error });
            return;
        }
        if (!Commit(pkg.path, part))
            return RaceUi::ShowMessage(renderer, menu.title, { Tr("B\u0142\u0105d zapisu. Sprawd\u017a pliki:", "Write failed. Check files:"), part, pkg.path + ".bak" });
        RaceUi::ShowMessage(renderer, pkg.tag, { pkg.path, direct ?
            Tr("Uruchom gr\u0119 ponownie.", "Restart the game.") :
            Tr("Zamknij gr\u0119 i zainstaluj pakiet.", "Exit the game and install this package.") });
    }
}

#endif
