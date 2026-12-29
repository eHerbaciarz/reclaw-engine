#pragma once
#include <cJSON.h>
#include <cstdlib>
#include <memory>
#include <string>
#include <sstream>

namespace UpdateRelease
{
    using std::string;
    constexpr size_t maxPackage = 256 * 1024 * 1024;
    struct Package
    {
        string name, path, tag, url, hash;
        size_t bytes = 0;
        unsigned long long epoch = 0;
    };

    // Per-file metadata in an invisible Markdown comment. Bind the epoch to
    // both the real asset name and GitHub's SHA-256 digest; no display label.
    inline unsigned long long ParseEpoch(const string& value)
    {
        if (value.empty() || value.size() > 10 || value.find_first_not_of("0123456789") != string::npos) return 0;
        return std::strtoull(value.c_str(), nullptr, 10);
    }

    inline unsigned long long BuildEpoch(const string& body, const string& name, const string& digest, const string& label)
    {
        const string prefix = "<!-- reclaw-build:", suffix = " " + name + " " + digest + " -->";
        std::istringstream lines(body);
        string line;
        unsigned long long epoch = 0;
        while (std::getline(lines, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.size() <= prefix.size() + suffix.size() || line.compare(0, prefix.size(), prefix) ||
                line.compare(line.size() - suffix.size(), suffix.size(), suffix)) continue;
            const auto candidate = ParseEpoch(line.substr(prefix.size(), line.size() - prefix.size() - suffix.size()));
            if (!candidate || (epoch && epoch != candidate)) return 0;
            epoch = candidate;
        }
        // Accept previously issued labelled assets as well.
        const string legacy = "reclaw-build:";
        return epoch ? epoch : (label.compare(0, legacy.size(), legacy) == 0 ? ParseEpoch(label.substr(legacy.size())) : 0);
    }

    inline bool Select(const string& json, Package& pkg, unsigned long long installedEpoch)
    {
        std::unique_ptr<cJSON, decltype(&cJSON_Delete)> list(cJSON_Parse(json.c_str()), cJSON_Delete);
        if (!cJSON_IsArray(list.get())) return false;
        auto get = cJSON_GetObjectItemCaseSensitive;
        auto text = [get](cJSON* node, const char* key) -> string {
            const char* s = cJSON_GetStringValue(get(node, key));
            return s ? s : "";
        };
        cJSON* release;
        cJSON_ArrayForEach(release, list.get())
        {
            // Only published public pre-releases are offered. Branch builds and
            // drafts are private development artifacts, not player updates.
            if (!cJSON_IsFalse(get(release, "draft")) || !cJSON_IsTrue(get(release, "prerelease"))) continue;
            const string tag = text(release, "tag_name");
            if (tag.size() < 2 || tag[0] != 'v' || tag[1] < '0' || tag[1] > '9' ||
                tag.size() > 40 || tag.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_") != string::npos) continue;
            cJSON* asset;
            cJSON_ArrayForEach(asset, get(release, "assets"))
            {
                if (text(asset, "name") != pkg.name) continue;
                const string url = "https://github.com/eHerbaciarz/reclaw-engine/releases/download/" + tag + "/" + pkg.name;
                const string digest = text(asset, "digest");
                const double size = cJSON_GetNumberValue(get(asset, "size"));
                const auto epoch = BuildEpoch(text(release, "body"), pkg.name, digest, text(asset, "label"));
                if (!installedEpoch || epoch <= installedEpoch || epoch <= pkg.epoch) continue;
                if (url != text(asset, "browser_download_url") || digest.size() != 71 ||
                    digest.compare(0, 7, "sha256:") || digest.find_first_not_of("0123456789abcdef", 7) != string::npos ||
                    !(size > 0 && size <= maxPackage) || size != static_cast<size_t>(size)) continue;
                pkg.tag = tag;
                pkg.hash = digest.substr(7);
                pkg.bytes = static_cast<size_t>(size);
                pkg.url = url;
                pkg.epoch = epoch;
            }
        }
        return pkg.epoch != 0;
    }

}
