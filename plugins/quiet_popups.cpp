// Quiet Popups -- plugins\mt_plugin_QuietPopups.dll.
//
// A save holding vehicles from a mod that is not installed (or not updated) opens one "Invalid vehicle type" /
// "This vehicle type is not supported" pop-up per vehicle at load, each to be clicked away (the user, 2026-11-10:
// "I don't need to know"). This watches the game's message functions, reads each message's text, and drops the ones
// about invalid or unsupported vehicles before they are shown. Every other message is shown as before.
//
// Settings: plugins\quiet_popups.ini, [General] Disabled; [QuietPopups] Words = the phrases that drop a message
// ("|"-separated, case-insensitive; default "invalid vehicle|vehicle type is not supported").
// The log lists the first messages each function carried, dropped or not, so a pop-up that still gets through can be
// matched by its real function and text.

#include <algorithm>
#include <string>
#include <vector>
#include "../include/mt_plugin.hpp"

using namespace mt;

static const wchar_t* INI = L"quiet_popups.ini";
static const char* const kFns[] = {"ShowMessagePopup", "ClientShowPopupMessage", "ClientShowSystemMessage", "ReceiveShowSystemMessage"};
static std::vector<std::string> words;
static uintptr_t fToStr, textCDO;
static int oInText = -1, oRet = -1, dropped;

static std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static std::string fromWide(uintptr_t data, int len) {
    std::string out;
    if (!data || len <= 0 || len > 4096) return out;
    std::vector<wchar_t> w(len);
    if (!api->read(data, w.data(), (size_t)len * 2)) return out;
    for (int i = 0; i < len && w[i]; i++) out += w[i] < 128 ? (char)w[i] : '?';
    return out;
}
// FText -> string through KismetTextLibrary.Conv_TextToString (the returned FString is left to leak: a few per load)
static std::string textOf(const unsigned char* ftext) {
    if (!fToStr || !textCDO || oInText < 0 || oRet <= oInText) return "";
    unsigned char p[0x40] = {0};
    memcpy(p + oInText, ftext, oRet - oInText);
    api->process_event(textCDO, fToStr, p);
    uintptr_t s; int len;
    memcpy(&s, p + oRet, 8); memcpy(&len, p + oRet + 8, 4);
    return fromWide(s, len);
}
// Every text a call carries: FText and FString parameters, by the property's class name (FField.ClassPrivate at +8,
// whose first member is its FName).
static std::string textsOf(uintptr_t func, void* parms) {
    std::string all;
    for (uintptr_t p = get<uintptr_t>(func + L().struct_child_props); p; p = get<uintptr_t>(p + L().field_next)) {
        std::string type = name(get<uint32_t>(get<uintptr_t>(p + 8)));
        int at = get<int32_t>(p + L().field_offset);
        const unsigned char* v = (const unsigned char*)parms + at;
        std::string t;
        if (type == "TextProperty") t = textOf(v);
        else if (type == "StrProperty") { uintptr_t d; int n; memcpy(&d, v, 8); memcpy(&n, v + 8, 4); t = fromWide(d, n); }
        if (!t.empty()) all += (all.empty() ? "" : " | ") + t;
    }
    return all;
}
// ---- the pop-up widget itself (2026-11-10: the vehicle pop-ups go through none of the message functions) ----
// Construct of any widget whose class reads like a pop-up: its texts are read from its own FText/FString properties and
// from the TextBlocks it points to, one frame later (the text is often set after construction), and a match is closed
// with RemoveFromParent.
static uintptr_t cTextBlock, cRichText, fRemove;
static std::string widgetTexts(uintptr_t w) {
    std::string all;
    auto add = [&](const std::string& t) { if (!t.empty()) all += (all.empty() ? "" : " | ") + t; };
    for (uintptr_t c = classOf(w); c; c = get<uintptr_t>(c + L().struct_super)) {
        for (uintptr_t p = get<uintptr_t>(c + L().struct_child_props); p; p = get<uintptr_t>(p + L().field_next)) {
            std::string type = name(get<uint32_t>(get<uintptr_t>(p + 8)));
            int at = get<int32_t>(p + L().field_offset);
            unsigned char v[16];
            if (!api->read(w + at, v, sizeof v)) continue;
            if (type == "TextProperty") add(textOf(v));
            else if (type == "StrProperty") { uintptr_t d; int n; memcpy(&d, v, 8); memcpy(&n, v + 8, 4); add(fromWide(d, n)); }
            else if (type == "ObjectProperty") {
                uintptr_t o; memcpy(&o, v, 8);
                if (!o || o < 0x10000) continue;
                uintptr_t oc = get<uintptr_t>(o + L().obj_class);
                if (!oc || !((cTextBlock && api->is_a(oc, cTextBlock)) || (cRichText && api->is_a(oc, cRichText)))) continue;
                int t = off(oc, "Text");
                unsigned char tv[16];
                if (t >= 0 && api->read(o + t, tv, sizeof tv)) add(textOf(tv));
            }
        }
        if (objName(c) == "UserWidget") break;
    }
    return all;
}
struct Pend { uintptr_t w; int idx; int tries; };
static std::vector<Pend> pend;
static void checkPending(void*) {
    std::vector<Pend> keep;
    for (auto& p : pend) {
        if (api->object(p.idx) != p.w) continue;
        std::string text = widgetTexts(p.w), l = lower(text);
        bool drop = false;
        for (auto& w : words) if (!w.empty() && l.find(w) != std::string::npos) drop = true;
        static int told;
        if (drop) {
            if (fRemove) { unsigned char q[8] = {0}; api->process_event(p.w, fRemove, q); }
            if (++dropped <= 5 || dropped % 25 == 0) MT_LOG("closed %s (%d so far): %s", objName(classOf(p.w)).c_str(), dropped, text.c_str());
        } else if (text.empty() && p.tries < 5) {
            keep.push_back({p.w, p.idx, p.tries + 1});  // no text yet: look again next frame
        } else if (told < 40) {
            told++;
            MT_LOG("pop-up left alone %s: %s", objName(classOf(p.w)).c_str(), text.empty() ? "(no text found)" : text.c_str());
        }
    }
    pend.swap(keep);
    if (!pend.empty()) api->run_on_game_thread(checkPending, nullptr);
}
static int onConstruct(uintptr_t obj, uintptr_t, void*, void*) {
    if (!obj) return 0;
    std::string n = lower(objName(classOf(obj)));
    bool popup = false;
    for (const char* k : {"popup", "dialog", "message", "error", "notice", "warning", "alert"}) if (n.find(k) != std::string::npos) popup = true;
    if (!popup) return 0;
    bool first = pend.empty();
    pend.push_back({obj, get<int>(obj + L().obj_index, -1), 0});
    if (first) api->run_on_game_thread(checkPending, nullptr);
    return 0;
}

static int onMessage(uintptr_t, uintptr_t func, void* parms, void*) {
    std::string text = textsOf(func, parms), l = lower(text);
    bool drop = false;
    for (auto& w : words) if (!w.empty() && l.find(w) != std::string::npos) drop = true;
    static int told;
    if (told < 30) { told++; MT_LOG("%s %s: %s", drop ? "DROPPED" : "shown", objName(func).c_str(), text.empty() ? "(no text read)" : text.c_str()); }
    if (drop && ++dropped % 25 == 0) MT_LOG("%d vehicle pop-ups dropped so far", dropped);
    return drop ? 1 : 0;
}

static DWORD WINAPI run(LPVOID) {
    if (!api->wait_engine(INFINITE)) return 0;
    fToStr = api->find_object("Function", "Conv_TextToString", "KismetTextLibrary");
    textCDO = api->find_object("KismetTextLibrary", "Default__KismetTextLibrary", "/Script/Engine");
    if (fToStr) { oInText = off(fToStr, "InText"); oRet = off(fToStr, "ReturnValue"); }
    cTextBlock = api->find_object("Class", "TextBlock", "/Script/UMG");
    cRichText = api->find_object("Class", "RichTextBlock", "/Script/UMG");
    fRemove = api->find_object("Function", "RemoveFromParent", "Widget");
    static const char* kC[] = {"Construct"};
    for (int i = 0; i < 120 && !api->watch_functions(kC, 1, onConstruct, nullptr); i++) Sleep(500);
    MT_LOG("watching pop-up widgets as they are built");
    // the functions load with their classes: keep trying until each one is watched
    std::vector<bool> got(sizeof kFns / sizeof *kFns);
    for (int tries = 0; tries < 600; tries++) {
        bool all = true;
        for (size_t i = 0; i < got.size(); i++) {
            if (got[i]) continue;
            const char* one[] = {kFns[i]};
            if (api->watch_functions(one, 1, onMessage, nullptr)) { got[i] = true; MT_LOG("watching %s", kFns[i]); }
            else all = false;
        }
        if (all) break;
        Sleep(500);
    }
    return 0;
}

static void demo() {  // the word match, without a game
    words = {"invalid vehicle", "vehicle type is not supported"};
    auto hit = [](const char* s) { std::string l = lower(s); for (auto& w : words) if (l.find(w) != std::string::npos) return true; return false; };
    if (!hit("Invalid vehicle type") || !hit("<Warning>This vehicle type is not supported</>") || hit("Delivery complete"))
        MT_LOG("SELF-CHECK FAILED: word match");
}

extern "C" __declspec(dllexport) int PluginInit(const MtApi* a) {
    if (!attach(a)) return 1;
    if (iniDisabled(INI)) return 0;
    demo();
    wchar_t buf[512] = {0};
    GetPrivateProfileStringW(L"QuietPopups", L"Words", L"invalid vehicle|vehicle type is not supported", buf, 512, iniPath(INI).c_str());
    words.clear();
    std::string w;
    for (wchar_t* c = buf;; c++) {
        if (!*c || *c == L'|') { if (!w.empty()) words.push_back(lower(w)); w.clear(); if (!*c) break; }
        else w += (char)*c;
    }
    MT_LOG("Quiet Popups: dropping messages with %zu phrase(s)", words.size());
    CloseHandle(CreateThread(nullptr, 0, run, nullptr, 0, nullptr));
    return 0;
}
