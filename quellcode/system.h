// Vocaluxe-Tools: Song-Ordner/Stick, Laufzeitkomponenten ("Treiber"), Mikrofone dual (Stereo).
#pragma once
#include "audio.h"
#include <shellapi.h>
#include <shlobj.h>
#include <functional>

// ---------------------------------------------------------------- Hilfen
static wstring ExeDir() {
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); wstring d = me; return d.substr(0, d.find_last_of(L'\\') + 1);
}
static bool Exists(const wstring& p) { return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static bool IsDir(const wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static wstring DirOf(const wstring& p) { return p.substr(0, p.find_last_of(L"\\/")); }
static wstring DriveOf(const wstring& p) { return p.size() >= 2 && p[1] == L':' ? p.substr(0, 2) : L""; }
static std::string ToUtf8(const wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
static wstring FromUtf8(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w;
}
static bool ReadFileBytes(const wstring& p, std::string& out) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(h, nullptr), got = 0; out.assign(sz, '\0');
    BOOL ok = ReadFile(h, &out[0], sz, &got, nullptr); CloseHandle(h); out.resize(got); return ok != FALSE;
}
static bool WriteFileBytes(const wstring& p, const std::string& data) {
    wstring tmp = p + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; BOOL ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr); CloseHandle(h);
    if (!ok || w != data.size()) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}
static void Backup(const wstring& p) { wstring b = p + L".bak"; if (!Exists(b)) CopyFileW(p.c_str(), b.c_str(), TRUE); }

// ---------------------------------------------------------------- Vocaluxe-Konfiguration
static std::string XmlEsc(const std::string& s) {
    std::string r; for (char c : s) { if (c == '&') r += "&amp;"; else if (c == '<') r += "&lt;"; else if (c == '>') r += "&gt;"; else r += c; } return r;
}
static std::string XmlUnesc(std::string s) {
    const char* e[][2] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&amp;", "&"}};
    for (auto& x : e) for (size_t q; (q = s.find(x[0])) != std::string::npos;) s.replace(q, strlen(x[0]), x[1]);
    return s;
}
static wstring ConfigPath(const wstring& vocExe) { return DirOf(vocExe) + L"\\Config.xml"; }

static std::vector<wstring> XmlValues(const wstring& file, const char* tag) {
    std::vector<wstring> r; std::string b; if (!ReadFileBytes(file, b)) return r;
    std::string open = std::string("<") + tag + ">", close = std::string("</") + tag + ">";
    for (size_t p = 0; (p = b.find(open, p)) != std::string::npos;) {
        p += open.size(); size_t e = b.find(close, p); if (e == std::string::npos) break;
        wstring v = FromUtf8(XmlUnesc(b.substr(p, e - p))); p = e;
        if (!v.empty() && std::find(r.begin(), r.end(), v) == r.end()) r.push_back(v);
    }
    return r;
}
static std::vector<wstring> ConfigSongFolders(const wstring& vocExe) { return XmlValues(ConfigPath(vocExe), "SongFolder"); }
static std::vector<wstring> VocaluxeMicNames(const wstring& vocExe) { return vocExe.empty() ? std::vector<wstring>() : XmlValues(ConfigPath(vocExe), "DeviceName"); }

// Ersetzt alle <SongFolder>-Eintraege in Config.xml. Liefert Fehlertext oder "".
static wstring WriteSongFolders(const wstring& vocExe, const std::vector<wstring>& folders) {
    wstring cfg = ConfigPath(vocExe); std::string b;
    if (!ReadFileBytes(cfg, b)) return L"Config.xml fehlt noch (Vocaluxe wurde noch nie gestartet). Der Pfad wird beim Start übergeben.";
    std::vector<std::string> lines; size_t s = 0;
    while (s <= b.size()) { size_t e = b.find('\n', s); if (e == std::string::npos) { lines.push_back(b.substr(s)); break; } lines.push_back(b.substr(s, e - s + 1)); s = e + 1; }
    int insertAt = -1; std::string indent = "    ", nl = b.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    std::vector<std::string> out;
    for (auto& l : lines) {
        bool isSong = l.find("<SongFolder>") != std::string::npos || l.find("<SongFolder />") != std::string::npos || l.find("<SongFolder/>") != std::string::npos;
        if (isSong) { if (insertAt < 0) { insertAt = (int)out.size(); indent = l.substr(0, l.find('<')); } continue; }
        out.push_back(l);
        if (insertAt < 0 && l.find("<Game>") != std::string::npos) { insertAt = -2 - (int)out.size(); indent = l.substr(0, l.find('<')) + "  "; }
    }
    if (insertAt == -1) return L"In Config.xml wurde kein <Game>-Abschnitt gefunden.";
    int pos = insertAt >= 0 ? insertAt : -2 - insertAt;
    std::vector<std::string> add; for (auto& f : folders) add.push_back(indent + "<SongFolder>" + XmlEsc(ToUtf8(f)) + "</SongFolder>" + nl);
    out.insert(out.begin() + pos, add.begin(), add.end());
    std::string nb; for (auto& l : out) nb += l;
    if (nb == b) return L"";
    Backup(cfg);
    return WriteFileBytes(cfg, nb) ? L"" : L"Config.xml konnte nicht geschrieben werden (Stick schreibgeschützt? Vocaluxe offen?).";
}

// Entfernt den ungueltigen <SongFolders>-Abschnitt aus Vocaluxe.exe.config (laesst .NET beim Start abstuerzen).
static bool RepairExeConfig(const wstring& vocExe) {
    wstring p = vocExe + L".config"; std::string b; if (!ReadFileBytes(p, b)) return false;
    size_t a = b.find("<SongFolders>"); if (a == std::string::npos) return false;
    size_t e = b.find("</SongFolders>", a); if (e == std::string::npos) return false;
    e += 14;
    size_t c = b.rfind("<!-- Song Folders Section -->", a); if (c != std::string::npos && a - c < 80) a = c;
    while (a > 0 && (b[a - 1] == ' ' || b[a - 1] == '\t')) a--;
    while (e < b.size() && (b[e] == '\r' || b[e] == '\n')) e++;
    Backup(p); b.erase(a, e - a);
    return WriteFileBytes(p, b);
}

// ---------------------------------------------------------------- Laufwerke und Suche
struct Drive { wstring root, label; UINT type; ULONGLONG size; };
static std::vector<Drive> ListDrives() {
    std::vector<Drive> r; wchar_t buf[512]; GetLogicalDriveStringsW(511, buf);
    UINT old = SetErrorMode(SEM_FAILCRITICALERRORS);
    for (wchar_t* p = buf; *p; p += wcslen(p) + 1) {
        Drive d; d.root = p; d.type = GetDriveTypeW(p);
        if (d.type == DRIVE_CDROM || d.type == DRIVE_NO_ROOT_DIR) continue;
        wchar_t lab[MAX_PATH] = L""; if (!GetVolumeInformationW(p, lab, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0)) continue;
        d.label = lab; ULARGE_INTEGER tot = {}; GetDiskFreeSpaceExW(p, nullptr, &tot, nullptr); d.size = tot.QuadPart;
        r.push_back(d);
    }
    SetErrorMode(old); return r;
}
static wstring DriveText(const Drive& d) {
    wchar_t b[300]; swprintf(b, 300, L"%ls  %ls  (%.0f GB%ls)", d.root.substr(0, 2).c_str(), d.label.empty() ? L"ohne Namen" : d.label.c_str(),
        d.size / 1e9, d.type == DRIVE_REMOVABLE ? L", USB-Stick/Wechseldatenträger" : d.type == DRIVE_FIXED ? L", Festplatte" : L"");
    return b;
}
static bool SkipDir(const wchar_t* n) {
    return n[0] == L'.' || !_wcsicmp(n, L"$RECYCLE.BIN") || !_wcsicmp(n, L"System Volume Information") || !_wcsicmp(n, L"Windows") ||
           !_wcsicmp(n, L"ProgramData") || !_wcsicmp(n, L"AppData");
}
static int CountSongs(const wstring& dir, int depth, int& budget) {   // zaehlt UltraStar-.txt-Dateien
    int n = 0; WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (--budget < 0) break;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth > 0 && !SkipDir(fd.cFileName)) n += CountSongs(dir + L"\\" + fd.cFileName, depth - 1, budget); }
        else { size_t l = wcslen(fd.cFileName); if (l > 4 && !_wcsicmp(fd.cFileName + l - 4, L".txt")) n++; }
    } while (FindNextFileW(h, &fd));
    FindClose(h); return n;
}
struct SongDir { wstring path; int songs; };
static void ScanDrive(const wstring& dir, int depth, std::vector<wstring>& vocs, std::vector<SongDir>& songs) {
    if (Exists(dir + L"\\Vocaluxe.exe")) vocs.push_back(dir + L"\\Vocaluxe.exe");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || SkipDir(fd.cFileName)) continue;
        wstring sub = dir + L"\\" + fd.cFileName;
        if (!_wcsicmp(fd.cFileName, L"Songs")) { int budget = 300000; int n = CountSongs(sub, 4, budget); if (n > 0) songs.push_back({sub, n}); continue; }
        if (depth > 0) ScanDrive(sub, depth - 1, vocs, songs);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// ---------------------------------------------------------------- Laufzeitkomponenten
static wstring Sys32() { wchar_t b[MAX_PATH]; GetSystemDirectoryW(b, MAX_PATH); return wstring(b) + L"\\"; }
static bool AllExist(std::initializer_list<const wchar_t*> files) { for (auto f : files) if (!Exists(Sys32() + f)) return false; return true; }
struct Comp { const wchar_t *key, *name, *why, *file; std::function<bool()> ok; };
static std::vector<Comp> Components() {
    return {
        {L"vc2010", L"Microsoft Visual C++ 2010 (x64)", L"für die Direct3D-Grafik (SlimDX)", L"vcredist2010_x64.exe",
         [] { return AllExist({L"msvcr100.dll", L"msvcp100.dll"}); }},
        {L"vc2015", L"Microsoft Visual C++ 2015–2022 (x64)", L"für Video und Tonhöhenerkennung", L"vc_redist2015-2022_x64.exe",
         [] { return AllExist({L"vcruntime140.dll", L"vcruntime140_1.dll", L"msvcp140.dll"}); }},
        {L"directx", L"DirectX-Endbenutzer-Runtime (Juni 2010)", L"d3dx9/10/11, XInput 1.3, X3DAudio – fehlt in Windows 10/11", L"directx_Jun2010_redist.exe",
         [] { return AllExist({L"d3dx9_43.dll", L"d3dx10_43.dll", L"d3dx11_43.dll", L"xinput1_3.dll", L"X3DAudio1_7.dll", L"D3DCompiler_43.dll", L"d3dcsx_43.dll"}); }},
        {L"dotnet", L".NET Framework 4.8", L"Vocaluxe braucht mindestens 4.7.1", L"ndp48-x86-x64-allos-enu.exe",
         [] { HKEY k; DWORD rel = 0, sz = sizeof rel;
              if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\NET Framework Setup\\NDP\\v4\\Full", 0, KEY_READ, &k) == ERROR_SUCCESS) {
                  RegQueryValueExW(k, L"Release", nullptr, nullptr, (BYTE*)&rel, &sz); RegCloseKey(k); }
              return rel >= 461308; }},
    };
}
static DWORD RunWait(const wstring& exe, const wstring& args) {
    wstring cmd = L"\"" + exe + L"\" " + args; STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return GetLastError() | 0x80000000;
    WaitForSingleObject(pi.hProcess, INFINITE); DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return code;
}
// Laeuft mit Adminrechten (eigener Prozess). Schreibt ein Protokoll.
static int InstallComponents(const wstring& keys, const wstring& logPath) {
    FILE* log = nullptr; _wfopen_s(&log, logPath.c_str(), L"w, ccs=UTF-8");
    wstring dir = ExeDir() + L"Treiber\\"; bool reboot = false;
    for (auto& c : Components()) {
        if (keys.find(c.key) == wstring::npos) continue;
        wstring f = dir + c.file;
        if (!Exists(f)) { if (log) fwprintf(log, L"%ls: Installer fehlt (%ls)\n", c.name, f.c_str()); continue; }
        DWORD code;
        if (!wcscmp(c.key, L"directx")) {
            wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); wstring t = wstring(tmp) + L"VocaluxeTools_DirectX";
            CreateDirectoryW(t.c_str(), nullptr);
            code = RunWait(f, L"/Q /T:\"" + t + L"\"");
            if (code == 0) code = RunWait(t + L"\\DXSETUP.exe", L"/silent");
        } else if (!wcscmp(c.key, L"vc2015")) code = RunWait(f, L"/install /quiet /norestart");
        else code = RunWait(f, L"/q /norestart");
        if (code == 3010 || code == 1641) reboot = true;
        bool ok = code == 0 || code == 3010 || code == 1641 || code == 1638 || code == 5100 || c.ok();
        if (log) fwprintf(log, L"%ls: %ls (Code %lu)\n", c.name, ok ? L"installiert" : L"FEHLER", code);
    }
    if (log) { if (reboot) fwprintf(log, L"Bitte den PC neu starten, um die Installation abzuschließen.\n"); fclose(log); }
    return 0;
}

// ---------------------------------------------------------------- Mikrofone dual (Stereo)
// Undokumentierte, aber seit Windows 7 stabile Schnittstelle der Windows-Soundsteuerung.
struct DECLSPEC_UUID("f8679f50-850a-41cf-9c72-430f290290c8") IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, PINT64, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, INT, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, INT, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};
static const CLSID CLSID_PolicyConfigClient = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
static const PROPERTYKEY PKEY_DisableSysFx = {{0x1da5d803, 0xd492, 0x4edd, {0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e}}, 5};

static wstring FormatText(const WAVEFORMATEX* f) {
    if (!f) return L"unbekannt";
    wchar_t b[100]; swprintf(b, 100, L"%d %ls, %d Bit, %d Hz", f->nChannels, f->nChannels == 1 ? L"Kanal" : L"Kanäle", f->wBitsPerSample, (int)f->nSamplesPerSec); return b;
}
static wstring DeviceFormatText(const wstring& id, int* channels = nullptr) {
    Com<IPolicyConfig> pc; WAVEFORMATEX* f = nullptr; wstring r = L"unbekannt";
    if (SUCCEEDED(CoCreateInstance(CLSID_PolicyConfigClient, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), (void**)&pc)) &&
        SUCCEEDED(pc->GetDeviceFormat(id.c_str(), FALSE, &f)) && f) { r = FormatText(f); if (channels) *channels = f->nChannels; CoTaskMemFree(f); }
    return r;
}
static WAVEFORMATEXTENSIBLE MakeFmt(int ch, int rate, int bits, bool isFloat) {
    WAVEFORMATEXTENSIBLE x = {}; x.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE; x.Format.nChannels = (WORD)ch; x.Format.nSamplesPerSec = rate;
    x.Format.wBitsPerSample = (WORD)(bits == 24 ? 32 : bits); x.Format.nBlockAlign = (WORD)(ch * x.Format.wBitsPerSample / 8);
    x.Format.nAvgBytesPerSec = rate * x.Format.nBlockAlign; x.Format.cbSize = 22;
    x.Samples.wValidBitsPerSample = (WORD)bits; x.dwChannelMask = ch == 2 ? SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT : SPEAKER_FRONT_CENTER;
    x.SubFormat = isFloat ? KSDATAFORMAT_SUBTYPE_IEEE_FLOAT : KSDATAFORMAT_SUBTYPE_PCM;
    if (bits == 24) { x.Format.wBitsPerSample = 24; x.Format.nBlockAlign = (WORD)(ch * 3); x.Format.nAvgBytesPerSec = rate * x.Format.nBlockAlign; }
    return x;
}
// Stellt ein Aufnahmegeraet auf 2 Kanaele. Liefert Text fuer das Protokoll; denied=true wenn Adminrechte noetig.
static wstring SetStereo(const wstring& id, const wstring& name, bool noFx, bool& denied) {
    Com<IPolicyConfig> pc; Com<IMMDeviceEnumerator> en; Com<IMMDevice> dev; Com<IAudioClient> ac;
    if (FAILED(CoCreateInstance(CLSID_PolicyConfigClient, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), (void**)&pc))) return name + L": Windows-Soundsteuerung nicht verfügbar";
    WAVEFORMATEX* cur = nullptr; pc->GetDeviceFormat(id.c_str(), FALSE, &cur);
    int rate = cur ? cur->nSamplesPerSec : 48000, bits = cur ? (cur->wFormatTag == WAVE_FORMAT_EXTENSIBLE ? ((WAVEFORMATEXTENSIBLE*)cur)->Samples.wValidBitsPerSample : cur->wBitsPerSample) : 16;
    int curCh = cur ? cur->nChannels : 0; if (cur) CoTaskMemFree(cur);
    wstring r;
    if (noFx) {
        PROPVARIANT pv; PropVariantInit(&pv); pv.vt = VT_UI4; pv.ulVal = 1;
        HRESULT h = pc->SetPropertyValue(id.c_str(), FALSE, PKEY_DisableSysFx, &pv);
        if (h == E_ACCESSDENIED) denied = true;
    }
    if (curCh == 2) return name + L": hat schon 2 Kanäle – passt.";
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en))) && SUCCEEDED(en->GetDevice(id.c_str(), &dev)))
        dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&ac);
    int rates[] = {rate, 48000, 44100, 32000, 22050, 16000}, bitsList[] = {bits, 16, 24};
    HRESULT last = E_FAIL;
    for (int pass = 0; pass < 2; pass++)          // 1. nur vom Geraet bestaetigte Formate, 2. ohne Pruefung
    for (int rt : rates) for (int bt : bitsList) {
        if (pass == 1 && (rt != rate || bt != bits)) continue;
        WAVEFORMATEXTENSIBLE f = MakeFmt(2, rt, bt, false);
        if (pass == 0 && ac && ac->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &f.Format, nullptr) != S_OK) continue;
        WAVEFORMATEXTENSIBLE mix = MakeFmt(2, rt, 32, true);
        last = pc->SetDeviceFormat(id.c_str(), &f.Format, &mix.Format);
        if (last == E_ACCESSDENIED) { denied = true; return name + L": braucht Administratorrechte"; }
        if (SUCCEEDED(last)) {
            int ch = 0; wstring now = DeviceFormatText(id, &ch);
            if (ch == 2) return name + L": auf 2 Kanäle umgestellt (" + now + L")";
        }
    }
    wchar_t b[32]; swprintf(b, 32, L"0x%08lX", (unsigned long)last);
    return name + L": das Gerät meldet kein 2-Kanal-Format (" + b + L"). Es liefert vermutlich nur ein Mikro.";
}
static int DualMain(const wstring& ids, bool noFx, const wstring& logPath) {   // auch fuer Admin-Prozess
    FILE* log = nullptr; _wfopen_s(&log, logPath.c_str(), L"w, ccs=UTF-8");
    auto devs = ListDevices(eCapture, false);
    for (auto& d : devs) if (ids.find(L"|" + d.id + L"|") != wstring::npos) {
        bool denied = false; wstring r = SetStereo(d.id, d.name, noFx, denied);
        if (log) fwprintf(log, L"%ls%ls\n", r.c_str(), denied ? L" [ADMIN]" : L"");
    }
    if (log) fclose(log);
    return 0;
}
