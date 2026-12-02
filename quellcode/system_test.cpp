// Tests fuer system.h:  system_test.exe stick <Laufwerk>   |   system_test.exe treiber   |   system_test.exe dual <Namensteil>
#include "system.h"
#include <cstdio>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")

static void P(const wstring& s) { std::string u = ToUtf8(s); fwrite(u.data(), 1, u.size(), stdout); fputs("\n", stdout); }

int wmain(int ac, wchar_t** av) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    wstring mode = ac > 1 ? av[1] : L"";
    if (mode == L"stick") {
        wstring drv = av[2];
        std::vector<wstring> vocs; std::vector<SongDir> songs; ScanDrive(drv, 4, vocs, songs);
        for (auto& v : vocs) P(L"Vocaluxe: " + v);
        for (auto& s : songs) P(L"Songs: " + s.path + L" (" + std::to_wstring(s.songs) + L")");
        if (vocs.empty() || songs.empty()) return 1;
        P(L"vorher: " + (ConfigSongFolders(vocs[0]).empty() ? L"-" : ConfigSongFolders(vocs[0])[0]));
        P(L"exe.config repariert: " + std::to_wstring(RepairExeConfig(vocs[0])));
        P(L"exe.config 2. Mal: " + std::to_wstring(RepairExeConfig(vocs[0])));
        std::vector<wstring> want; for (auto& s : songs) want.push_back(s.path);
        wstring e = WriteSongFolders(vocs[0], want); P(L"schreiben: " + (e.empty() ? L"OK" : e));
        for (auto& f : ConfigSongFolders(vocs[0])) P(L"nachher: " + f);
        auto mics = VocaluxeMicNames(vocs[0]); for (auto& m : mics) P(L"Mikro in Config: " + m);
        return 0;
    }
    if (mode == L"treiber") {
        for (auto& c : Components()) P(wstring(c.name) + L": " + (c.ok() ? L"vorhanden" : L"FEHLT") + L"  Installer: " + (Exists(ExeDir() + L"..\\Vocaluxe-Tools\\Treiber\\" + c.file) ? L"da" : L"fehlt"));
        return 0;
    }
    if (mode == L"dual") {
        for (auto& d : ListDevices(eCapture, false)) {
            if (Lower(d.name).find(Lower(av[2])) == wstring::npos) continue;
            P(L"Gerät: " + d.name + L" | jetzt " + DeviceFormatText(d.id));
            // zum Testen erst auf 1 Kanal stellen
            Com<IPolicyConfig> pc; CoCreateInstance(CLSID_PolicyConfigClient, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), (void**)&pc);
            WAVEFORMATEX* cur = nullptr; pc->GetDeviceFormat(d.id.c_str(), FALSE, &cur);
            WAVEFORMATEXTENSIBLE m1 = MakeFmt(1, cur->nSamplesPerSec, cur->wBitsPerSample == 24 ? 24 : 16, false), mx = MakeFmt(1, cur->nSamplesPerSec, 32, true);
            CoTaskMemFree(cur);
            HRESULT h = pc->SetDeviceFormat(d.id.c_str(), &m1.Format, &mx.Format);
            wchar_t b[40]; swprintf(b, 40, L"0x%08lX", (unsigned long)h);
            P(L"auf 1 Kanal gestellt: " + wstring(b) + L" | jetzt " + DeviceFormatText(d.id));
            bool denied = false; P(L"SetStereo: " + SetStereo(d.id, d.name, false, denied) + (denied ? L" [ADMIN]" : L""));
            P(L"Ergebnis: " + DeviceFormatText(d.id));
        }
        return 0;
    }
    return 2;
}
