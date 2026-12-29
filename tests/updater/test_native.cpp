#include "OpenClaw/Engine/Race/UpdateRelease.h"
#include <cassert>
#include <iostream>
using namespace UpdateRelease;
std::string release(std::string tag, int epoch, bool pre=true, bool draft=false) {
    return "{\"tag_name\":\"" + tag + "\",\"prerelease\":" + (pre?"true":"false") + ",\"draft\":" + (draft?"true":"false") + ",\"assets\":[{\"name\":\"reclaw-switch.nro\",\"label\":\"reclaw-build:" + std::to_string(epoch) + "\",\"size\":3,\"digest\":\"sha256:" + std::string(64,'a') + "\",\"browser_download_url\":\"https://github.com/eHerbaciarz/reclaw-engine/releases/download/" + tag + "/reclaw-switch.nro\"}]}";
}
int main() {
    Package p; p.name = "reclaw-switch.nro";
    std::string data = "["+release("v9",90,false)+","+release("v8",80,true,true)+","+release("test-switch",70)+","+release("v2",20)+","+release("v3",30)+"]";
    assert(Select(data,p,10) && p.tag=="v3" && p.epoch==30 && p.bytes==3);
    Package current; current.name = p.name;
    assert(!Select(data,current,30));
    assert(!Select(data,current,0));
    Package wrong; wrong.name = "reclaw-vita.vpk";
    assert(!Select(data,wrong,10));
    assert(!Select("not-json",wrong,10));
    Package wii; wii.name = "reclaw-wii.dol";
    std::string wiiRelease = release("v4",40);
    for (size_t pos = 0; (pos = wiiRelease.find("reclaw-switch.nro", pos)) != std::string::npos;)
        wiiRelease.replace(pos, std::string("reclaw-switch.nro").size(), "reclaw-wii.dol");
    assert(Select("[" + wiiRelease + "]", wii, 30) && wii.tag == "v4");
    Package wiiAlready; wiiAlready.name = wii.name;
    assert(!Select("[" + wiiRelease + "]", wiiAlready, 40));
    const string digest = "sha256:" + string(64,'a');
    const string suffix = " reclaw-switch.nro " + digest + " -->";
    const string record = "<!-- reclaw-build:50" + suffix;
    assert(BuildEpoch("notes\r\n" + record + "\r\n", p.name, digest, "") == 50);
    assert(BuildEpoch(record, p.name, "sha256:" + string(64,'b'), "") == 0);
    assert(BuildEpoch(record, "reclaw-vita.vpk", digest, "") == 0);
    assert(BuildEpoch(record+"\n<!-- reclaw-build:60"+suffix, p.name, digest, "") == 0);
    assert(BuildEpoch("<!-- reclaw-build:bad"+suffix, p.name, digest, "") == 0);
    assert(BuildEpoch("", p.name, digest, "reclaw-build:42") == 42);
    auto normal = release("v5",50);
    const string old = "\"label\":\"reclaw-build:50\",";
    normal.replace(normal.find(old), old.size(), "\"label\":null,");
    normal.insert(1, "\"body\":\"" + record + "\",");
    Package named; named.name = p.name;
    assert(Select("["+normal+"]",named,10) && named.epoch==50);
    std::cout << "Native release policy: PASS\n";
}
