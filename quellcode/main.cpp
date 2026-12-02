// Vocaluxe-Tools: Startet Vocaluxe vom USB-Stick und kuemmert sich um alles drumherum:
// Mithoeren (Gesang ueber Lautsprecher), Song-Ordner, fehlende Laufzeitkomponenten, Mikrofone dual.
#include "system.h"
#include <commctrl.h>
#include <commdlg.h>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// ---------------------------------------------------------------- Einstellungen (portabel neben der exe)
struct Settings {
    wstring outId, mics, vocaluxe, songsRel; bool micsAuto = true, on = true, autostart = false, autofix = true;
    int vol[SLOTS] = {100, 100, 100, 100}, master = 80, reverb = 15;
} S;
static wstring iniPath;
static wstring IniPath() {
    if (!iniPath.empty()) return iniPath;
    iniPath = ExeDir() + L"Vocaluxe-Tools.ini";
    HANDLE h = CreateFileW(iniPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return iniPath; }
    wchar_t p[MAX_PATH]; SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, p);   // exe-Ordner schreibgeschuetzt
    wstring d = wstring(p) + L"\\Vocaluxe-Tools"; CreateDirectoryW(d.c_str(), nullptr); return iniPath = d + L"\\Vocaluxe-Tools.ini";
}
static wstring IniGet(const wchar_t* k, const wchar_t* def) { wchar_t b[8192]; GetPrivateProfileStringW(L"s", k, def, b, 8192, IniPath().c_str()); return b; }
static void LoadSettings() {
    S.outId = IniGet(L"Ausgabe", L""); S.mics = IniGet(L"Mikros", L"*"); S.micsAuto = S.mics == L"*";
    S.vocaluxe = IniGet(L"Vocaluxe", L""); S.songsRel = IniGet(L"Songs", L"");
    S.on = IniGet(L"An", L"1") == L"1"; S.autostart = IniGet(L"Autostart", L"0") == L"1"; S.autofix = IniGet(L"PfadAnpassen", L"1") == L"1";
    for (int i = 0; i < SLOTS; i++) S.vol[i] = _wtoi(IniGet((L"Vol" + std::to_wstring(i + 1)).c_str(), L"100").c_str());
    S.master = _wtoi(IniGet(L"Gesamt", L"80").c_str()); S.reverb = _wtoi(IniGet(L"Hall", L"15").c_str());
}
static void SaveSettings() {
    auto w = [](const wchar_t* k, const wstring& v) { WritePrivateProfileStringW(L"s", k, v.c_str(), IniPath().c_str()); };
    w(L"Ausgabe", S.outId); w(L"Mikros", S.micsAuto ? L"*" : S.mics); w(L"Vocaluxe", S.vocaluxe); w(L"Songs", S.songsRel);
    w(L"An", S.on ? L"1" : L"0"); w(L"Autostart", S.autostart ? L"1" : L"0"); w(L"PfadAnpassen", S.autofix ? L"1" : L"0");
    for (int i = 0; i < SLOTS; i++) w((L"Vol" + std::to_wstring(i + 1)).c_str(), std::to_wstring(S.vol[i]));
    w(L"Gesamt", std::to_wstring(S.master)); w(L"Hall", std::to_wstring(S.reverb));
}
static std::vector<wstring> Split(const wstring& s) {
    std::vector<wstring> r; size_t a = 0;
    while (a < s.size()) { size_t b = s.find(L'|', a); if (b == wstring::npos) b = s.size(); if (b > a) r.push_back(s.substr(a, b - a)); a = b + 1; }
    return r;
}
// Song-Ordner sind ohne Laufwerksbuchstaben gespeichert ("\Songs") und gelten fuer das Laufwerk von Vocaluxe.
static std::vector<wstring> SongFoldersNow() {
    std::vector<wstring> r; wstring drv = DriveOf(S.vocaluxe);
    for (auto& rel : Split(S.songsRel)) { wstring p = rel.size() > 1 && rel[1] == L':' ? rel : drv + rel; if (IsDir(p)) r.push_back(p); }
    return r;
}

static bool LooksLikeSingstar(const wstring& name) {
    wstring n = Lower(name);
    return n.find(L"wireless mic") != wstring::npos || n.find(L"usbmic") != wstring::npos || n.find(L"singstar") != wstring::npos;
}

// ---------------------------------------------------------------- Oberflaeche
enum {
    ID_TAB = 50, ID_START, ID_AUTOSTART, ID_ON = 100, ID_MICLIST, ID_OUT, ID_MEASURE, ID_VOL = 200, ID_MASTER = 220, ID_REVERB,
    ID_DRIVE = 300, ID_DRIVEREF, ID_SCAN, ID_SONGLIST, ID_WRITE, ID_COPY, ID_AUTOFIX, ID_PICKVOC,
    ID_COMPLIST = 400, ID_INSTALL, ID_RECHECK, ID_DUALLIST = 500, ID_DUAL, ID_NOFX, ID_SOUNDCPL,
    ID_TIMER = 1, ID_SLOW = 2
};
static HWND hWnd, hTab, hStartBtn, hSummary, hAuto;
static HWND hOn, hList, hOut, hStatus, hInfo, hVol[SLOTS], hMeter[SLOTS], hSlotLbl[SLOTS], hMaster, hReverb, hMeasure;
static HWND hDrive, hVocLbl, hSongList, hCopy, hStickLog, hAutofix;
static HWND hCompList, hInstall, hDrvLog, hDualList, hDualLog, hNoFx;
static std::vector<HWND> pages[5]; static int curPage = 0, building = 0;
static HFONT fNorm, fBig, fHuge; static int dpi = 96;
static Engine E; static std::vector<Dev> capDevs, outDevs; static wstring devSig, defOut;
static bool fillingList = false, restartPending = false; static double restartAt = 0;
static HANDLE vocProc = nullptr; static float meterVal[SLOTS];
static std::vector<Drive> drives; static std::vector<SongDir> foundSongs; static wstring foundVoc;
static HANDLE elevProc = nullptr; static int elevKind = 0; static wstring elevLog;
static int Sc(int v) { return MulDiv(v, dpi, 96); }

static HWND Make(const wchar_t* cls, const wchar_t* txt, DWORD st, int x, int y, int w, int h, int id, HFONT f = nullptr) {
    HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | st, Sc(x), Sc(y), Sc(w), Sc(h), hWnd, (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)(f ? f : fNorm), TRUE); pages[building].push_back(c); return c;
}
static HWND MakeList(int x, int y, int w, int h, int id, bool checks, std::initializer_list<std::pair<const wchar_t*, int>> cols) {
    HWND l = Make(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | WS_BORDER | (cols.size() == 1 ? LVS_NOCOLUMNHEADER : 0), x, y, w, h, id);
    ListView_SetExtendedListViewStyle(l, (checks ? LVS_EX_CHECKBOXES : 0) | LVS_EX_FULLROWSELECT);
    int i = 0; for (auto& c : cols) { LVCOLUMNW lc = {}; lc.mask = LVCF_WIDTH | LVCF_TEXT; lc.cx = Sc(c.second); lc.pszText = (LPWSTR)c.first; ListView_InsertColumn(l, i++, &lc); }
    return l;
}
static void ListAdd(HWND l, int row, const wstring& a, const wstring& b = L"", bool check = false) {
    LVITEMW it = {}; it.mask = LVIF_TEXT; it.iItem = row; it.pszText = (LPWSTR)a.c_str(); ListView_InsertItem(l, &it);
    if (!b.empty()) ListView_SetItemText(l, row, 1, (LPWSTR)b.c_str());
    ListView_SetCheckState(l, row, check);
}
static void ShowPage(int p) {
    curPage = p;
    for (int i = 0; i < 5; i++) for (HWND c : pages[i]) ShowWindow(c, i == p ? SW_SHOW : SW_HIDE);
    TabCtrl_SetCurSel(hTab, p);
}
static void RefreshSummary(); static void ScanStick(); static void FillCompList(); static void FillDualList();
static void OpenPage(int p) {
    ShowPage(p);
    if (p == 0) RefreshSummary(); if (p == 2 && foundSongs.empty()) ScanStick(); if (p == 3) FillCompList(); if (p == 4) FillDualList();
}
static void SetText(HWND h, const wstring& s) { wchar_t old[4096]; GetWindowTextW(h, old, 4096); if (s != old) SetWindowTextW(h, s.c_str()); }

// ---------------------------------------------------------------- Mithoeren
static std::vector<Dev> SelectedMics() {
    std::vector<Dev> r;
    if (S.micsAuto) {
        auto voc = VocaluxeMicNames(S.vocaluxe);
        for (auto& d : capDevs) if (std::find(voc.begin(), voc.end(), d.name) != voc.end() || LooksLikeSingstar(d.name)) r.push_back(d);
    } else {
        for (auto& d : capDevs) if (S.mics.find(L"|" + d.id + L"|") != wstring::npos) r.push_back(d);
    }
    return r;
}
static void FillDualList();
static void FillLists() {
    fillingList = true;
    auto sel = SelectedMics();
    ListView_DeleteAllItems(hList);
    for (size_t i = 0; i < capDevs.size(); i++) {
        bool on = std::any_of(sel.begin(), sel.end(), [&](const Dev& d) { return d.id == capDevs[i].id; });
        ListAdd(hList, (int)i, capDevs[i].name + (capDevs[i].ch > 1 ? L"  (" + std::to_wstring(capDevs[i].ch) + L" Kanäle)" : L""), L"", on);
    }
    SendMessageW(hOut, CB_RESETCONTENT, 0, 0);
    SendMessageW(hOut, CB_ADDSTRING, 0, (LPARAM)L"Windows-Standardgerät");
    int cur = 0;
    for (size_t i = 0; i < outDevs.size(); i++) { SendMessageW(hOut, CB_ADDSTRING, 0, (LPARAM)outDevs[i].name.c_str()); if (outDevs[i].id == S.outId) cur = (int)i + 1; }
    SendMessageW(hOut, CB_SETCURSEL, cur, 0);
    fillingList = false;
    FillDualList();
}
static void RestartEngine() {
    restartPending = false;
    E.Stop();
    for (int s = 0; s < SLOTS; s++) { SetWindowTextW(hSlotLbl[s], (L"Mikro " + std::to_wstring(s + 1)).c_str()); EnableWindow(hVol[s], FALSE); }
    SetWindowTextW(hOn, S.on ? L"Mithören: AN" : L"Mithören: AUS");
    if (!S.on) { SetText(hStatus, L"Mithören ist ausgeschaltet."); return; }
    auto mics = SelectedMics();
    if (mics.empty()) { SetText(hStatus, L"Kein Mikrofon ausgewählt. SingStar-Empfänger einstecken oder unten ein Mikrofon ankreuzen."); return; }
    bool ok = E.Start(mics, S.outId);
    for (size_t s = 0; s < E.slotNames.size() && s < SLOTS; s++) {
        SetWindowTextW(hSlotLbl[s], (L"Mikro " + std::to_wstring(s + 1) + L": " + E.slotNames[s]).c_str()); EnableWindow(hVol[s], TRUE);
    }
    wstring st = ok ? L"Läuft: " + std::to_wstring(E.slotNames.size()) + L" Mikro-Kanal/Kanäle → " + E.outName : L"Fehler: " + E.status;
    if (ok && !E.status.empty()) st += L"\r\n" + E.status;
    for (auto& m : mics) if (ok && m.ch == 1 && LooksLikeSingstar(m.name))
        st += L"\r\nHinweis: „" + m.name + L"“ liefert nur 1 Kanal – Reiter „Mikrofone dual“ öffnen.";
    SetText(hStatus, st);
    if (!ok) { restartPending = true; restartAt = NowMs() + 3000; }
}
static void PollDevices() {
    auto c = ListDevices(eCapture, false), o = ListDevices(eRender, false);
    wstring sig, dflt = DefaultRenderId();
    for (auto& d : c) sig += d.id + L";"; sig += L"#"; for (auto& d : o) sig += d.id + L";";
    if (sig == devSig && dflt == defOut) return;
    bool onlyDefault = sig == devSig;
    devSig = sig; defOut = dflt;
    if (onlyDefault && !S.outId.empty()) return;
    capDevs = ListDevices(eCapture, true); outDevs = ListDevices(eRender, false);
    FillLists(); RestartEngine();
}
static void UpdateMeters() {
    for (int s = 0; s < SLOTS; s++) {
        float p = G.peak[s].exchange(0.f);
        float db = p > 1e-5f ? 20 * log10f(p) : -100; float v = std::max(0.f, std::min(100.f, (db + 60) / 60 * 100));
        meterVal[s] = std::max(v, meterVal[s] - 4);
        if (curPage == 1) SendMessageW(hMeter[s], PBM_SETPOS, (int)meterVal[s], 0);
    }
    float mr = G.measResult; wchar_t b[300];
    if (G.measuring) swprintf(b, 300, L"Messe … Mikro direkt vor den Lautsprecher halten.");
    else if (mr == -1) swprintf(b, 300, L"Messung fehlgeschlagen: Piepton kam nicht im Mikro an (Mikro an? näher an den Lautsprecher?).");
    else if (mr > 0) swprintf(b, 300, L"Gemessen Mund → Lautsprecher: %.0f ms (unter ~25 ms hört man praktisch keine Verzögerung).", mr);
    else if (E.run) swprintf(b, 300, L"Interne Verzögerung ≈ %.0f ms  (Mikro %.1f + Ausgleich %.1f + Ausgabe %.1f ms)%ls%ls",
        G.capMs + G.fifoMs + G.outMs, (float)G.capMs, (float)G.fifoMs, (float)G.outMs,
        G.howl ? L"   ⚠ Rückkopplung – Lautstärke reduziert" : L"", G.drops > 0 ? (L"   Aussetzer: " + std::to_wstring(G.drops)).c_str() : L"");
    else b[0] = 0;
    SetText(hInfo, b);
    EnableWindow(hMeasure, E.run && !G.measuring);
}
static void ApplyLevels() {
    for (int s = 0; s < SLOTS; s++) G.vol[s] = S.vol[s] / 100.f;
    G.master = S.master / 100.f; G.reverb = S.reverb / 100.f * 0.5f;
}

// ---------------------------------------------------------------- Vocaluxe finden und starten
static wstring FindVocaluxe() {
    if (Exists(S.vocaluxe)) return S.vocaluxe;
    wstring me = ExeDir();
    // 1. auf demselben Laufwerk wie die Tools (USB-Stick)
    std::vector<wstring> v; std::vector<SongDir> dummy;
    if (Exists(me + L"Vocaluxe.exe")) return me + L"Vocaluxe.exe";
    ScanDrive(DirOf(me.substr(0, me.size() - 1)), 1, v, dummy);
    if (!v.empty()) return v[0];
    wstring drv = DriveOf(me); v.clear(); dummy.clear();
    if (GetDriveTypeW((drv + L"\\").c_str()) == DRIVE_REMOVABLE) { ScanDrive(drv, 2, v, dummy); if (!v.empty()) return v[0]; }
    // 2. uebliche Orte auf diesem PC
    wchar_t prof[MAX_PATH]; GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH);
    for (wstring r : {wstring(prof) + L"\\Downloads", wstring(prof) + L"\\Desktop", wstring(prof) + L"\\Documents",
                      wstring(L"C:\\Program Files"), wstring(L"C:\\Program Files (x86)"), wstring(L"C:\\Games"), wstring(L"C:\\Spiele")}) {
        v.clear(); ScanDrive(r, 1, v, dummy); if (!v.empty()) return v[0];
    }
    return L"";
}
static void RefreshSummary();
// Traegt die gemerkten Song-Ordner mit dem aktuellen Laufwerksbuchstaben ein. Liefert Meldung.
static wstring FixSongPath(bool force) {
    if (S.vocaluxe.empty()) return L"";
    auto want = SongFoldersNow(); if (want.empty()) return L"";
    RepairExeConfig(S.vocaluxe);
    auto have = ConfigSongFolders(S.vocaluxe);
    if (!force && have == want) return L"";
    wstring err = WriteSongFolders(S.vocaluxe, want);
    return err.empty() ? L"Song-Pfad eingetragen: " + want[0] + (want.size() > 1 ? L" (+" + std::to_wstring(want.size() - 1) + L")" : L"") : err;
}
static bool StartVocaluxe() {
    if (vocProc && WaitForSingleObject(vocProc, 0) == WAIT_TIMEOUT) { MessageBoxW(hWnd, L"Vocaluxe läuft bereits.", L"Vocaluxe-Tools", MB_ICONINFORMATION); return true; }
    if (!Exists(S.vocaluxe)) S.vocaluxe = FindVocaluxe();
    if (S.vocaluxe.empty()) {
        wchar_t f[MAX_PATH] = L"Vocaluxe.exe";
        OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = hWnd; o.lpstrFilter = L"Vocaluxe.exe\0Vocaluxe.exe\0";
        o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrTitle = L"Wo liegt Vocaluxe.exe?"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&o)) return false;
        S.vocaluxe = f;
    }
    SaveSettings();
    if (S.autofix) FixSongPath(false);
    wstring dir = DirOf(S.vocaluxe), args;
    if (!Exists(ConfigPath(S.vocaluxe)))       // erster Start: Pfad als Parameter (Vocaluxe trennt an - und /)
        for (auto& f : SongFoldersNow()) if (f.find_first_of(L"-/") == wstring::npos) args += L" -songfolder " + f;
    SHELLEXECUTEINFOW se = {}; se.cbSize = sizeof se; se.fMask = SEE_MASK_NOCLOSEPROCESS; se.lpFile = S.vocaluxe.c_str();
    se.lpParameters = args.c_str(); se.lpDirectory = dir.c_str(); se.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&se)) { MessageBoxW(hWnd, L"Vocaluxe konnte nicht gestartet werden.", L"Vocaluxe-Tools", MB_ICONERROR); return false; }
    if (vocProc) CloseHandle(vocProc);
    vocProc = se.hProcess;
    if (S.micsAuto) { FillLists(); RestartEngine(); }
    return true;
}

// ---------------------------------------------------------------- USB-Stick & Songs
static void FillDrives() {
    drives = ListDrives(); SendMessageW(hDrive, CB_RESETCONTENT, 0, 0);
    int sel = -1; wstring pref = DriveOf(S.vocaluxe.empty() ? ExeDir() : S.vocaluxe);
    for (size_t i = 0; i < drives.size(); i++) {
        SendMessageW(hDrive, CB_ADDSTRING, 0, (LPARAM)DriveText(drives[i]).c_str());
        if (!_wcsnicmp(drives[i].root.c_str(), pref.c_str(), 2)) sel = (int)i;
        if (sel < 0 && drives[i].type == DRIVE_REMOVABLE) sel = (int)i;
    }
    SendMessageW(hDrive, CB_SETCURSEL, std::max(sel, 0), 0);
}
static wstring SelDrive() { int i = (int)SendMessageW(hDrive, CB_GETCURSEL, 0, 0); return i >= 0 && i < (int)drives.size() ? drives[i].root.substr(0, 2) : L""; }
static void ScanStick() {
    wstring drv = SelDrive(); if (drv.empty()) return;
    HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    std::vector<wstring> vocs; foundSongs.clear(); ScanDrive(drv, 4, vocs, foundSongs);
    SetCursor(old);
    foundVoc = vocs.empty() ? L"" : vocs[0];
    SetText(hVocLbl, foundVoc.empty() ? L"Vocaluxe: auf " + drv + L" nicht gefunden – unten auf den Stick kopieren." : L"Vocaluxe: " + foundVoc);
    auto cur = SongFoldersNow();
    ListView_DeleteAllItems(hSongList);
    for (size_t i = 0; i < foundSongs.size(); i++) {
        bool on = cur.empty() ? i == 0 : std::find(cur.begin(), cur.end(), foundSongs[i].path) != cur.end();
        ListAdd(hSongList, (int)i, foundSongs[i].path, std::to_wstring(foundSongs[i].songs), on);
    }
    wstring log = foundSongs.empty() ? L"Kein Ordner „Songs“ mit Liedern gefunden. Lege die Lieder in einen Ordner namens „Songs“ (z. B. " + drv + L"\\Vocaluxe\\Songs)."
                                     : std::to_wstring(foundSongs.size()) + L" Song-Ordner gefunden. Haken setzen und „Song-Pfad eintragen“ klicken.";
    SetText(hStickLog, log);
    wstring me = ExeDir(); bool toolsOnStick = !_wcsnicmp(me.c_str(), drv.c_str(), 2);
    EnableWindow(hCopy, foundVoc.empty() || !toolsOnStick);
}
static void WriteSongPath() {
    if (foundVoc.empty()) { SetText(hStickLog, L"Auf diesem Laufwerk ist kein Vocaluxe. Erst kopieren oder anderes Laufwerk wählen."); return; }
    std::vector<wstring> sel;
    for (size_t i = 0; i < foundSongs.size(); i++) if (ListView_GetCheckState(hSongList, (int)i)) sel.push_back(foundSongs[i].path);
    if (sel.empty()) { SetText(hStickLog, L"Bitte mindestens einen Song-Ordner ankreuzen."); return; }
    S.vocaluxe = foundVoc; S.songsRel.clear();
    for (auto& p : sel) S.songsRel += (DriveOf(p) == DriveOf(foundVoc) ? p.substr(2) : p) + L"|";
    SaveSettings();
    bool repaired = RepairExeConfig(S.vocaluxe);
    wstring err = WriteSongFolders(S.vocaluxe, SongFoldersNow());
    wstring msg = err.empty() ? L"✓ In " + ConfigPath(S.vocaluxe) + L" eingetragen:\r\n   " + sel[0] + (sel.size() > 1 ? L" und " + std::to_wstring(sel.size() - 1) + L" weitere" : L"")
                              : L"Hinweis: " + err;
    if (repaired) msg += L"\r\n✓ Fehlerhaften Abschnitt <SongFolders> aus Vocaluxe.exe.config entfernt (Sicherung: .bak).";
    msg += L"\r\nAuf anderen PCs passen die Tools den Laufwerksbuchstaben beim Start automatisch an.";
    SetText(hStickLog, msg); RefreshSummary();
}
static bool CopyFolder(const wstring& from, const wstring& to) {
    wstring src = from + L"\\*"; src.push_back(L'\0'); wstring dst = to; dst.push_back(L'\0');
    SHFILEOPSTRUCTW op = {}; op.hwnd = hWnd; op.wFunc = FO_COPY; op.pFrom = src.c_str(); op.pTo = dst.c_str();
    op.fFlags = FOF_NOCONFIRMMKDIR; op.lpszProgressTitle = L"Kopiere auf den USB-Stick …";
    return SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
}
static void CopyToStick() {
    wstring drv = SelDrive(); if (drv.empty()) return;
    wstring me = ExeDir(); me.pop_back();
    wstring msg;
    if (foundVoc.empty()) {
        wstring src = Exists(S.vocaluxe) && DriveOf(S.vocaluxe) != drv ? DirOf(S.vocaluxe) : L"";
        if (src.empty()) { wstring f = FindVocaluxe(); if (!f.empty() && DriveOf(f) != drv) src = DirOf(f); }
        if (src.empty()) { SetText(hStickLog, L"Auf diesem PC wurde kein Vocaluxe gefunden, das kopiert werden könnte."); return; }
        if (MessageBoxW(hWnd, (L"Vocaluxe (inklusive Songs-Ordner darin) von\n" + src + L"\nnach " + drv + L"\\Vocaluxe kopieren?").c_str(), L"Vocaluxe-Tools", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        if (CopyFolder(src, drv + L"\\Vocaluxe")) msg += L"✓ Vocaluxe nach " + drv + L"\\Vocaluxe kopiert.\r\n"; else { SetText(hStickLog, L"Kopieren abgebrochen oder fehlgeschlagen."); return; }
    }
    if (_wcsnicmp(me.c_str(), drv.c_str(), 2)) {
        if (CopyFolder(me, drv + L"\\Vocaluxe-Tools")) msg += L"✓ Vocaluxe-Tools nach " + drv + L"\\Vocaluxe-Tools kopiert. Ab jetzt die Tools vom Stick starten.\r\n";
    }
    ScanStick(); SetText(hStickLog, msg + L"Jetzt Song-Ordner ankreuzen und „Song-Pfad eintragen“ klicken.");
}

// ---------------------------------------------------------------- Treiber / Laufzeitkomponenten
static int MissingCount() { int n = 0; for (auto& c : Components()) if (!c.ok()) n++; return n; }
static void FillCompList() {
    ListView_DeleteAllItems(hCompList); int row = 0;
    for (auto& c : Components()) {
        bool ok = c.ok(), have = Exists(ExeDir() + L"Treiber\\" + c.file);
        ListAdd(hCompList, row, c.name, ok ? L"✓ vorhanden" : have ? L"✗ fehlt – wird installiert" : L"✗ fehlt (Installer nicht im Ordner Treiber)", !ok);
        ListView_SetItemText(hCompList, row, 2, (LPWSTR)c.why); row++;
    }
    ListAdd(hCompList, row, L"SingStar-Mikrofone (USB / Funk)", L"✓ kein Treiber nötig");
    ListView_SetItemText(hCompList, row, 2, (LPWSTR)L"Windows-Standardtreiber");
    ListAdd(hCompList, row + 1, L"GStreamer, FFmpeg, PortAudio", L"✓ bei Vocaluxe dabei");
    ListView_SetItemText(hCompList, row + 1, 2, (LPWSTR)L"liegen im Vocaluxe-Ordner libs");
    for (int i = row; i <= row + 1; i++) ListView_SetItemState(hCompList, i, 0, LVIS_STATEIMAGEMASK);   // reine Info-Zeilen
    EnableWindow(hInstall, MissingCount() > 0 && !elevProc);
}
static bool RunElevated(const wstring& args, int kind) {
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    elevLog = wstring(tmp) + L"Vocaluxe-Tools_" + std::to_wstring(GetTickCount()) + L".log";
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH);
    wstring a = args + L" \"" + elevLog + L"\"";
    SHELLEXECUTEINFOW se = {}; se.cbSize = sizeof se; se.fMask = SEE_MASK_NOCLOSEPROCESS; se.hwnd = hWnd; se.lpVerb = L"runas";
    se.lpFile = me; se.lpParameters = a.c_str(); se.nShow = SW_HIDE;
    if (!ShellExecuteExW(&se) || !se.hProcess) return false;
    elevProc = se.hProcess; elevKind = kind; return true;
}
static void InstallMissing() {
    wstring keys; auto comps = Components();
    for (size_t i = 0; i < comps.size(); i++) if (ListView_GetCheckState(hCompList, (int)i) && !comps[i].ok()) keys += wstring(comps[i].key) + L",";
    if (keys.empty()) { SetText(hDrvLog, L"Nichts ausgewählt – alles Nötige ist vorhanden."); return; }
    if (RunElevated(L"--installiere " + keys, 1)) {
        SetText(hDrvLog, L"Installiere … das kann einige Minuten dauern (.NET bis zu 10 Minuten). Bitte warten.");
        EnableWindow(hInstall, FALSE);
    } else SetText(hDrvLog, L"Installation abgebrochen (Administratorrechte wurden nicht erteilt).");
}

// ---------------------------------------------------------------- Mikrofone dual
static void FillDualList() {
    if (!hDualList) return;
    ListView_DeleteAllItems(hDualList);
    for (size_t i = 0; i < capDevs.size(); i++) {
        int ch = 0; wstring f = DeviceFormatText(capDevs[i].id, &ch);
        ListAdd(hDualList, (int)i, capDevs[i].name, f, LooksLikeSingstar(capDevs[i].name) && ch != 2);
    }
}
static wstring ReadLog(const wstring& p) { std::string b; if (!ReadFileBytes(p, b)) return L""; if (b.size() >= 3 && (unsigned char)b[0] == 0xEF) b.erase(0, 3); return FromUtf8(b); }
static void MakeDual() {
    wstring ids = L"|";
    for (size_t i = 0; i < capDevs.size(); i++) if (ListView_GetCheckState(hDualList, (int)i)) ids += capDevs[i].id + L"|";
    if (ids == L"|") { SetText(hDualLog, L"Bitte das SingStar-Mikrofon ankreuzen."); return; }
    bool noFx = SendMessageW(hNoFx, BM_GETCHECK, 0, 0) == BST_CHECKED;
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); wstring log = wstring(tmp) + L"Vocaluxe-Tools_dual.log";
    E.Stop();
    DualMain(ids, noFx, log);
    wstring r = ReadLog(log);
    if (r.find(L"[ADMIN]") != wstring::npos) {    // nochmal mit Adminrechten
        if (RunElevated(L"--dual " + ids + (noFx ? L" 1" : L" 0"), 2)) { SetText(hDualLog, L"Windows fragt nach Administratorrechten …"); return; }
        for (size_t q; (q = r.find(L" [ADMIN]")) != wstring::npos;) r.erase(q, 8);
        r += L"Hinweis: Ohne Administratorrechte konnte nicht alles geändert werden.\r\n";
    }
    SetText(hDualLog, r + L"Vocaluxe danach neu starten, falls es offen ist.");
    FillDualList(); RestartEngine(); RefreshSummary();
}

// ---------------------------------------------------------------- Startseite
static void RefreshSummary() {
    wstring s;
    if (S.vocaluxe.empty()) s += L"✗  Vocaluxe nicht gefunden → Reiter „USB-Stick & Songs“\r\n\r\n";
    else s += L"✓  Vocaluxe: " + S.vocaluxe + L"\r\n\r\n";
    auto sf = SongFoldersNow();
    if (sf.empty()) {
        auto cfg = S.vocaluxe.empty() ? std::vector<wstring>() : ConfigSongFolders(S.vocaluxe);
        bool okCfg = !cfg.empty() && std::all_of(cfg.begin(), cfg.end(), [](const wstring& p) { return IsDir(p); });
        s += okCfg ? L"✓  Songs: " + cfg[0] + L" (aus Vocaluxe-Konfiguration)\r\n\r\n" : L"✗  Song-Ordner nicht eingerichtet → Reiter „USB-Stick & Songs“\r\n\r\n";
    } else s += L"✓  Songs: " + sf[0] + (sf.size() > 1 ? L" (+" + std::to_wstring(sf.size() - 1) + L")" : L"") + L" – Pfad wird automatisch angepasst\r\n\r\n";
    int miss = MissingCount();
    s += miss ? L"✗  " + std::to_wstring(miss) + L" Laufzeitkomponente(n) fehlen → Reiter „Treiber“\r\n\r\n" : L"✓  Alle Laufzeitkomponenten vorhanden\r\n\r\n";
    wstring mic; for (auto& d : capDevs) if (LooksLikeSingstar(d.name)) mic += (d.ch == 2 ? L"✓  " : L"✗  ") + d.name + (d.ch == 2 ? L": 2 Kanäle (2 Sänger)" : L": nur 1 Kanal → Reiter „Mikrofone dual“") + L"\r\n";
    s += mic.empty() ? L"–  Kein SingStar-Empfänger eingesteckt\r\n\r\n" : mic + L"\r\n";
    s += S.on ? (E.run ? L"✓  Mithören läuft (" + E.outName + L")" : L"–  Mithören wartet auf Mikrofon") : L"–  Mithören ist aus";
    SetText(hSummary, s);
}

// ---------------------------------------------------------------- Fenster
static void BuildUi() {
    hTab = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, Sc(8), Sc(8), Sc(624), Sc(26), hWnd, (HMENU)ID_TAB, nullptr, nullptr);
    SendMessageW(hTab, WM_SETFONT, (WPARAM)fNorm, TRUE);
    const wchar_t* names[] = {L"Start", L"Mithören", L"USB-Stick && Songs", L"Treiber", L"Mikrofone dual"};
    for (int i = 0; i < 5; i++) { TCITEMW t = {}; t.mask = TCIF_TEXT; t.pszText = (LPWSTR)names[i]; TabCtrl_InsertItem(hTab, i, &t); }
    const int Y = 44;
    // Start
    building = 0;
    Make(L"STATIC", L"Vocaluxe-Tools", 0, 24, Y, 400, 30, 0, fHuge);
    hStartBtn = Make(L"BUTTON", L"▶  Vocaluxe starten", BS_PUSHBUTTON, 24, Y + 44, 280, 56, ID_START, fHuge);
    Make(L"STATIC", L"Stellt Song-Pfad und Mithören ein und startet Vocaluxe.", 0, 320, Y + 54, 290, 40, 0);
    hSummary = Make(L"STATIC", L"", SS_LEFT, 24, Y + 120, 590, 300, 0);
    hAuto = Make(L"BUTTON", L"Beim Öffnen der Tools Vocaluxe sofort starten und mit Vocaluxe zusammen beenden", BS_AUTOCHECKBOX, 24, Y + 520, 590, 24, ID_AUTOSTART);
    // Mithoeren
    building = 1;
    Make(L"STATIC", L"Gesang der Mikrofone über die Lautsprecher", 0, 24, Y, 400, 24, 0, fBig);
    hOn = Make(L"BUTTON", L"Mithören: AN", BS_PUSHBUTTON, 460, Y - 4, 150, 30, ID_ON, fBig);
    hStatus = Make(L"STATIC", L"", SS_LEFT, 24, Y + 30, 586, 46, 0);
    for (int s = 0; s < SLOTS; s++) {
        int y = Y + 80 + s * 34;
        hSlotLbl[s] = Make(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 24, y + 4, 250, 20, 0);
        hVol[s] = Make(TRACKBAR_CLASSW, L"", TBS_NOTICKS, 276, y, 170, 28, ID_VOL + s);
        SendMessageW(hVol[s], TBM_SETRANGE, TRUE, MAKELPARAM(0, 200)); SendMessageW(hVol[s], TBM_SETPOS, TRUE, S.vol[s]);
        hMeter[s] = Make(PROGRESS_CLASSW, L"", PBS_SMOOTH, 456, y + 6, 154, 14, 0);
    }
    Make(L"STATIC", L"Gesamtlautstärke", 0, 24, Y + 222, 250, 20, 0);
    hMaster = Make(TRACKBAR_CLASSW, L"", TBS_NOTICKS, 276, Y + 218, 170, 28, ID_MASTER);
    SendMessageW(hMaster, TBM_SETRANGE, TRUE, MAKELPARAM(0, 200)); SendMessageW(hMaster, TBM_SETPOS, TRUE, S.master);
    Make(L"STATIC", L"Hall", 0, 24, Y + 254, 250, 20, 0);
    hReverb = Make(TRACKBAR_CLASSW, L"", TBS_NOTICKS, 276, Y + 250, 170, 28, ID_REVERB);
    SendMessageW(hReverb, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100)); SendMessageW(hReverb, TBM_SETPOS, TRUE, S.reverb);
    hMeasure = Make(L"BUTTON", L"Latenz messen", BS_PUSHBUTTON, 456, Y + 222, 154, 28, ID_MEASURE);
    hInfo = Make(L"STATIC", L"", SS_LEFT, 24, Y + 286, 586, 34, 0);
    Make(L"STATIC", L"Lautsprecher:", 0, 24, Y + 330, 100, 20, 0);
    hOut = Make(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL, 124, Y + 326, 486, 300, ID_OUT);
    Make(L"STATIC", L"Mikrofone (automatisch: SingStar und die in Vocaluxe eingestellten):", 0, 24, Y + 362, 586, 20, 0);
    hList = MakeList(24, Y + 382, 586, 150, ID_MICLIST, true, {{L"", 560}});
    // USB-Stick & Songs
    building = 2;
    Make(L"STATIC", L"Welches Laufwerk ist der Vocaluxe-Stick?", 0, 24, Y, 586, 20, 0, fBig);
    hDrive = Make(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL, 24, Y + 28, 420, 300, ID_DRIVE);
    Make(L"BUTTON", L"Aktualisieren", BS_PUSHBUTTON, 452, Y + 26, 158, 28, ID_DRIVEREF);
    Make(L"BUTTON", L"Stick durchsuchen", BS_PUSHBUTTON, 24, Y + 64, 200, 30, ID_SCAN);
    hVocLbl = Make(L"STATIC", L"", SS_LEFT | SS_PATHELLIPSIS, 24, Y + 104, 586, 20, 0);
    Make(L"STATIC", L"Gefundene Song-Ordner (anhaken, welche Vocaluxe nutzen soll):", 0, 24, Y + 130, 586, 20, 0);
    hSongList = MakeList(24, Y + 150, 586, 140, ID_SONGLIST, true, {{L"Ordner", 470}, {L"Lieder", 80}});
    Make(L"BUTTON", L"Song-Pfad in Vocaluxe eintragen", BS_PUSHBUTTON, 24, Y + 300, 260, 32, ID_WRITE, fBig);
    hCopy = Make(L"BUTTON", L"Vocaluxe + Tools von diesem PC auf den Stick kopieren", BS_PUSHBUTTON, 24, Y + 342, 400, 30, ID_COPY);
    Make(L"BUTTON", L"Vocaluxe.exe selbst wählen …", BS_PUSHBUTTON, 432, Y + 342, 178, 30, ID_PICKVOC);
    hAutofix = Make(L"BUTTON", L"Bei jedem Start den Laufwerksbuchstaben automatisch anpassen (anderer PC = anderer Buchstabe)", BS_AUTOCHECKBOX, 24, Y + 380, 586, 24, ID_AUTOFIX);
    hStickLog = Make(L"STATIC", L"", SS_LEFT, 24, Y + 412, 586, 120, 0);
    // Treiber
    building = 3;
    Make(L"STATIC", L"Fehlende Laufzeitkomponenten installieren", 0, 24, Y, 586, 22, 0, fBig);
    Make(L"STATIC", L"Vocaluxe braucht diese Microsoft-Komponenten. Die Installer liegen im Ordner „Treiber“ neben den Tools – es muss nichts heruntergeladen werden.", 0, 24, Y + 26, 586, 36, 0);
    hCompList = MakeList(24, Y + 68, 586, 170, ID_COMPLIST, true, {{L"Komponente", 215}, {L"Status", 140}, {L"Wofür", 225}});
    hInstall = Make(L"BUTTON", L"Alle fehlenden installieren", BS_PUSHBUTTON, 24, Y + 248, 240, 34, ID_INSTALL, fBig);
    Make(L"BUTTON", L"Erneut prüfen", BS_PUSHBUTTON, 274, Y + 250, 140, 30, ID_RECHECK);
    hDrvLog = Make(L"STATIC", L"Windows fragt einmal nach Administratorrechten.", SS_LEFT, 24, Y + 294, 586, 200, 0);
    // Mikrofone dual
    building = 4;
    Make(L"STATIC", L"Mikrofone dual einrichten (2 Sänger)", 0, 24, Y, 586, 22, 0, fBig);
    Make(L"STATIC", L"SingStar-Empfänger liefern beide Mikros als Stereo-Signal (links = Mikro 1, rechts = Mikro 2). Steht das Gerät in Windows auf 1 Kanal, funktioniert nur ein Mikro.", 0, 24, Y + 26, 586, 36, 0);
    hDualList = MakeList(24, Y + 68, 586, 170, ID_DUALLIST, true, {{L"Aufnahmegerät", 370}, {L"Format jetzt", 190}});
    hNoFx = Make(L"BUTTON", L"Audioverbesserungen ausschalten (hilft, wenn Mikro 2 trotzdem stumm bleibt)", BS_AUTOCHECKBOX, 24, Y + 246, 586, 24, ID_NOFX);
    SendMessageW(hNoFx, BM_SETCHECK, BST_CHECKED, 0);
    Make(L"BUTTON", L"Ausgewählte auf 2 Kanäle umstellen", BS_PUSHBUTTON, 24, Y + 278, 300, 34, ID_DUAL, fBig);
    Make(L"BUTTON", L"Windows-Soundeinstellungen", BS_PUSHBUTTON, 334, Y + 280, 200, 30, ID_SOUNDCPL);
    hDualLog = Make(L"STATIC", L"", SS_LEFT, 24, Y + 324, 586, 200, 0);

    SendMessageW(hAuto, BM_SETCHECK, S.autostart ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(hAutofix, BM_SETCHECK, S.autofix ? BST_CHECKED : BST_UNCHECKED, 0);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        hWnd = h; BuildUi(); ApplyLevels();
        SetTimer(h, ID_TIMER, 40, nullptr); SetTimer(h, ID_SLOW, 1500, nullptr);
        return 0;
    case WM_HSCROLL: {
        HWND c = (HWND)l; int v = (int)SendMessageW(c, TBM_GETPOS, 0, 0);
        for (int s = 0; s < SLOTS; s++) if (c == hVol[s]) S.vol[s] = v;
        if (c == hMaster) S.master = v; if (c == hReverb) S.reverb = v;
        ApplyLevels(); return 0;
    }
    case WM_NOTIFY: {
        auto* nm = (NMLISTVIEW*)l;
        if (nm->hdr.hwndFrom == hTab && nm->hdr.code == TCN_SELCHANGE) {
            OpenPage(TabCtrl_GetCurSel(hTab));
        }
        if (nm->hdr.hwndFrom == hList && nm->hdr.code == LVN_ITEMCHANGED && !fillingList && (nm->uChanged & LVIF_STATE) &&
            ((nm->uNewState ^ nm->uOldState) & LVIS_STATEIMAGEMASK)) {
            S.micsAuto = false; S.mics = L"|";
            for (size_t i = 0; i < capDevs.size(); i++) if (ListView_GetCheckState(hList, (int)i)) S.mics += capDevs[i].id + L"|";
            SaveSettings(); restartPending = true; restartAt = NowMs() + 300;
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_START: StartVocaluxe(); RefreshSummary(); break;
        case ID_AUTOSTART: S.autostart = SendMessageW(hAuto, BM_GETCHECK, 0, 0) == BST_CHECKED; SaveSettings(); break;
        case ID_ON: S.on = !S.on; SaveSettings(); RestartEngine(); break;
        case ID_OUT:
            if (HIWORD(w) == CBN_SELCHANGE) { int i = (int)SendMessageW(hOut, CB_GETCURSEL, 0, 0); S.outId = i <= 0 ? L"" : outDevs[i - 1].id; SaveSettings(); RestartEngine(); }
            break;
        case ID_MEASURE: G.measResult = -2; G.measureReq = true; G.measuring = true; break;
        case ID_DRIVEREF: FillDrives(); ScanStick(); break;
        case ID_DRIVE: if (HIWORD(w) == CBN_SELCHANGE) ScanStick(); break;
        case ID_SCAN: ScanStick(); break;
        case ID_WRITE: WriteSongPath(); break;
        case ID_COPY: CopyToStick(); break;
        case ID_PICKVOC: {
            wchar_t f[MAX_PATH] = L"Vocaluxe.exe";
            OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = h; o.lpstrFilter = L"Vocaluxe.exe\0Vocaluxe.exe\0";
            o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
            if (GetOpenFileNameW(&o)) { S.vocaluxe = f; SaveSettings(); FillDrives(); ScanStick(); }
            break;
        }
        case ID_AUTOFIX: S.autofix = SendMessageW(hAutofix, BM_GETCHECK, 0, 0) == BST_CHECKED; SaveSettings(); break;
        case ID_INSTALL: InstallMissing(); break;
        case ID_RECHECK: FillCompList(); RefreshSummary(); break;
        case ID_DUAL: MakeDual(); break;
        case ID_SOUNDCPL: ShellExecuteW(h, nullptr, L"control.exe", L"mmsys.cpl,,1", nullptr, SW_SHOWNORMAL); break;
        }
        return 0;
    case WM_TIMER:
        if (w == ID_TIMER) {
            UpdateMeters();
            if (restartPending && NowMs() > restartAt) RestartEngine();
            if (E.failed && !E.run && !restartPending && S.on) { restartPending = true; restartAt = NowMs() + 1000; }
            if (elevProc && WaitForSingleObject(elevProc, 0) == WAIT_OBJECT_0) {
                CloseHandle(elevProc); elevProc = nullptr; wstring r = ReadLog(elevLog); DeleteFileW(elevLog.c_str());
                if (elevKind == 1) { SetText(hDrvLog, r.empty() ? L"Installation beendet." : r); FillCompList(); }
                else { for (size_t q; (q = r.find(L" [ADMIN]")) != wstring::npos;) r.erase(q, 8); SetText(hDualLog, r + L"Vocaluxe danach neu starten, falls es offen ist."); devSig.clear(); PollDevices(); RestartEngine(); }
                RefreshSummary();
            }
        } else {
            PollDevices();
            if (curPage == 0) RefreshSummary();
            if (vocProc && WaitForSingleObject(vocProc, 0) == WAIT_OBJECT_0) {
                CloseHandle(vocProc); vocProc = nullptr;
                if (S.autofix) FixSongPath(false);     // Config.xml wurde evtl. beim ersten Start angelegt
                if (S.autostart) DestroyWindow(h);
            }
        }
        return 0;
    case WM_CTLCOLORSTATIC: SetBkColor((HDC)w, GetSysColor(COLOR_WINDOW)); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_PAINT: {    // Trennlinie unter den Reitern
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        RECT ln = {Sc(8), Sc(33), r.right - Sc(8), Sc(34)}; FillRect(dc, &ln, GetSysColorBrush(COLOR_3DSHADOW)); EndPaint(h, &ps); return 0;
    }
    case WM_DESTROY: E.Stop(); SaveSettings(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// Selbsttest Mithoeren: Vocaluxe-Tools.exe --test "Mikro-Namensteil" "Lautsprecher-Namensteil"
static int SelfTest(const wstring& micPart, const wstring& outPart) {
    FILE* o = nullptr; _wfopen_s(&o, L"selbsttest.txt", L"w, ccs=UTF-8");
    auto mics = ListDevices(eCapture, true); auto outs = ListDevices(eRender, false);
    std::vector<Dev> sel; wstring outId;
    for (auto& d : mics) if (Lower(d.name).find(Lower(micPart)) != wstring::npos) sel.push_back(d);
    for (auto& d : outs) if (Lower(d.name).find(Lower(outPart)) != wstring::npos) outId = d.id;
    if (micPart == L"loopback") { testLoopback = true; sel.push_back(mics[0]); }
    G.master = 0.3f; G.reverb = 0;
    Engine* e = new Engine; bool ok = e->Start(sel, outId);
    fwprintf(o, L"Start: %ls %ls\n%ls", ok ? L"OK" : L"FEHLER", e->status.c_str(), e->info.c_str());
    for (int i = 0; i < 10; i++) {
        Sleep(1000);
        fwprintf(o, L"t=%2ds intern %.1f ms (Mikro %.1f + Ausgleich %.1f + Ausgabe %.1f) Aussetzer %d, spaet %d, Pegel %.4f\n", i + 1,
            G.capMs + G.fifoMs + G.outMs, (float)G.capMs, (float)G.fifoMs, (float)G.outMs, (int)G.drops, (int)G.late, (float)G.peak[0].exchange(0.f));
    }
    for (int r = 0; r < 2; r++) {
        G.measResult = -2; G.measureReq = true; G.measuring = true;
        for (int i = 0; i < 100 && G.measuring; i++) Sleep(100);
        fwprintf(o, L"Messung %d: %.1f ms\n", r + 1, (float)G.measResult);
    }
    e->Stop(); fwprintf(o, L"Ende, Fehler=%d\n", (int)e->failed); fclose(o); return 0;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int show) {
    int ac = 0; LPWSTR* av = CommandLineToArgvW(GetCommandLineW(), &ac);
    if (ac >= 2 && av[1][0] == L'-' && av[1][1] == L'-') {      // Hilfsmodi (auch fuer den Admin-Prozess)
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (!wcscmp(av[1], L"--test") && ac >= 4) return SelfTest(av[2], av[3]);
        if (!wcscmp(av[1], L"--installiere") && ac >= 4) return InstallComponents(av[2], av[3]);
        if (!wcscmp(av[1], L"--dual") && ac >= 5) return DualMain(av[2], !wcscmp(av[3], L"1"), av[4]);
        return 1;
    }
    HANDLE one = CreateMutexW(nullptr, TRUE, L"VocaluxeTools_einmal");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND o = FindWindowW(L"VocaluxeTools", nullptr); if (o) { ShowWindow(o, SW_RESTORE); SetForegroundWindow(o); }
        return 0;
    }
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES | ICC_TAB_CLASSES}; InitCommonControlsEx(&ic);
    { HDC dc = GetDC(nullptr); dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(nullptr, dc); }
    NONCLIENTMETRICSW ncm = {sizeof ncm}; SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
    fNorm = CreateFontIndirectW(&ncm.lfMessageFont);
    LOGFONTW lf = ncm.lfMessageFont; lf.lfHeight = lf.lfHeight * 12 / 10; lf.lfWeight = FW_SEMIBOLD; fBig = CreateFontIndirectW(&lf);
    lf.lfHeight = ncm.lfMessageFont.lfHeight * 17 / 10; fHuge = CreateFontIndirectW(&lf);
    LoadSettings();
    S.vocaluxe = FindVocaluxe();
    if (S.autofix) FixSongPath(false);
    WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"VocaluxeTools";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.hIcon = S.vocaluxe.empty() ? LoadIcon(nullptr, IDI_APPLICATION) : ExtractIconW(hi, S.vocaluxe.c_str(), 0);
    RegisterClassW(&wc);
    RECT r = {0, 0, Sc(640), Sc(620)}; DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; AdjustWindowRect(&r, st, FALSE);
    hWnd = CreateWindowW(L"VocaluxeTools", L"Vocaluxe-Tools", st, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, hi, nullptr);
    FillDrives();
    PollDevices();
    FillCompList();
    int miss = MissingCount();
    { wchar_t pg[8]; OpenPage(GetEnvironmentVariableW(L"VT_SEITE", pg, 8) ? _wtoi(pg) : miss ? 3 : 0); }
    RefreshSummary();
    ShowWindow(hWnd, show);
    if (miss) SetText(hDrvLog, L"Auf diesem PC fehlen Komponenten, die Vocaluxe braucht. Bitte „Alle fehlenden installieren“ klicken – Windows fragt einmal nach Administratorrechten.");
    else if (S.autostart) StartVocaluxe();
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(hWnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    CoUninitialize(); CloseHandle(one);
    return 0;
}
