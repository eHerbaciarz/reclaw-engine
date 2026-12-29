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
    std::cout << "Native release policy: PASS\n";
}
