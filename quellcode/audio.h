// Audio-Teil (Mithoeren): Geraeteliste und Engine mit minimaler Latenz.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <avrt.h>
#include <ks.h>
#include <ksmedia.h>
#include <string>
#include <vector>
#include <thread>
#include <memory>
#include <algorithm>
#include <cwctype>
#include "dsp.h"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "avrt.lib")
using std::wstring;
const int SLOTS = 4;

template <class T> struct Com {   // minimaler COM-Zeiger
    T* p = nullptr;
    ~Com() { if (p) p->Release(); }
    T** operator&() { if (p) { p->Release(); p = nullptr; } return &p; }
    T* operator->() const { return p; }
    operator T*() const { return p; }
};

static double NowMs() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart * 1000.0 / f.QuadPart;
}
static wstring Lower(wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }

struct Dev { wstring id, name; int ch = 0; };
static std::vector<Dev> ListDevices(EDataFlow flow, bool withChannels) {
    std::vector<Dev> v; Com<IMMDeviceEnumerator> en;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en)))) return v;
    Com<IMMDeviceCollection> col; if (FAILED(en->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &col))) return v;
    UINT n = 0; col->GetCount(&n);
    for (UINT i = 0; i < n; i++) {
        Com<IMMDevice> d; if (FAILED(col->Item(i, &d))) continue;
        Dev x; LPWSTR id = nullptr; d->GetId(&id); x.id = id; CoTaskMemFree(id);
        Com<IPropertyStore> ps; PROPVARIANT pv; PropVariantInit(&pv);
        if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR) x.name = pv.pwszVal;
        PropVariantClear(&pv);
        if (withChannels) {
            Com<IAudioClient> c; WAVEFORMATEX* f = nullptr;
            if (SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c)) && SUCCEEDED(c->GetMixFormat(&f))) { x.ch = f->nChannels; CoTaskMemFree(f); }
        }
        v.push_back(x);
    }
    return v;
}
static wstring DefaultRenderId() {
    Com<IMMDeviceEnumerator> en; Com<IMMDevice> d; LPWSTR id = nullptr; wstring r;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en))) &&
        SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &d)) && SUCCEEDED(d->GetId(&id))) { r = id; CoTaskMemFree(id); }
    return r;
}

// ---------------------------------------------------------------- Audio-Engine
struct Shared {   // GUI <-> Audio
    std::atomic<float> vol[SLOTS], master{0.8f}, reverb{0.15f}, peak[SLOTS];
    std::atomic<bool> howl{false}, measureReq{false}, measuring{false};
    std::atomic<float> measResult{-2};      // -2 nichts, -1 fehlgeschlagen, sonst ms
    std::atomic<float> capMs{0}, fifoMs{0}, outMs{0};
    std::atomic<int> drops{0}, late{0}, outExtra{0};
    Shared() { for (int i = 0; i < SLOTS; i++) { vol[i] = 1; peak[i] = 0; } }
} G;

struct DbgEv { double t; int kind, a, b; float f; };
static DbgEv dbg[20000]; static std::atomic<int> dbgN{0}; static bool dbgOn = false;
static void Dbg(int kind, int a, int b, float f) { if (!dbgOn) return; int i = dbgN++; if (i < 20000) dbg[i] = {NowMs(), kind, a, b, f}; }
struct Capture {
    wstring id, name; Com<IAudioClient> client; Com<IAudioCaptureClient> cap; HANDLE ev = nullptr;
    int ch = 1, fifoCh = 1, slot0 = 0; double rate = 48000, periodMs = 10; std::unique_ptr<Fifo> fifo; HighPass hp[MAXCH];
    std::thread th;
};

// Initialisiert einen Shared-Mode-Strom mit kleinster moeglicher Periode (IAudioClient3), Ausgabe immer float.
static bool testLoopback = false;
static HRESULT OpenStream(IMMDevice* dev, bool capture, Com<IAudioClient>& out, WAVEFORMATEX*& fmt, UINT32& period, HANDLE ev, wstring& how) {
    for (int attempt = 0; attempt < 2; attempt++) {
        Com<IAudioClient> c;
        HRESULT hr = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c); if (FAILED(hr)) return hr;
        Com<IAudioClient2> c2;
        if (attempt == 0 && SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(&c2)))) {   // RAW: ohne Klangeffekte = weniger Latenz
            AudioClientProperties p = {}; p.cbSize = sizeof p; p.eCategory = AudioCategory_Other; p.Options = AUDCLNT_STREAMOPTIONS_RAW;
            if (FAILED(c2->SetClientProperties(&p))) continue;
        }
        WAVEFORMATEX* f = nullptr; if (FAILED(hr = c->GetMixFormat(&f))) return hr;
        bool isFloat = f->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
            (f->wFormatTag == WAVE_FORMAT_EXTENSIBLE && ((WAVEFORMATEXTENSIBLE*)f)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
        DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST;
        hr = E_FAIL;
        Com<IAudioClient3> c3;
        if (capture && testLoopback) flags |= AUDCLNT_STREAMFLAGS_LOOPBACK;
        if (isFloat && !(flags & AUDCLNT_STREAMFLAGS_LOOPBACK) && SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(&c3)))) {
            UINT32 def = 0, fund = 0, mn = 0, mx = 0;
            if (SUCCEEDED(c3->GetSharedModeEnginePeriod(f, &def, &fund, &mn, &mx))) {
                hr = c3->InitializeSharedAudioStream(flags, mn, f, nullptr);
                if (SUCCEEDED(hr)) how = L"niedrige Latenz";
                if (FAILED(hr)) {        // Periode schon von anderem Programm festgelegt -> deren Wert nehmen
                    WAVEFORMATEX* f2 = nullptr; UINT32 cur = 0;
                    if (SUCCEEDED(c3->GetCurrentSharedModeEnginePeriod(&f2, &cur))) {
                        CoTaskMemFree(f2); c3.p->Release(); c3.p = nullptr;
                        if (SUCCEEDED(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c)) &&
                            SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(&c3)))) {
                            hr = c3->InitializeSharedAudioStream(flags, cur, f, nullptr);
                            if (SUCCEEDED(hr)) how = L"geteilte Periode";
                        }
                    }
                }
            }
        }
        if (FAILED(hr)) {                // klassischer Weg
            if (c3.p) { c3.p->Release(); c3.p = nullptr; }
            CoTaskMemFree(f); f = nullptr;
            if (FAILED(hr = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c))) return hr;
            if (FAILED(hr = c->GetMixFormat(&f))) return hr;
            WAVEFORMATEX fl = {}; fl.wFormatTag = WAVE_FORMAT_IEEE_FLOAT; fl.nChannels = f->nChannels; fl.nSamplesPerSec = f->nSamplesPerSec;
            fl.wBitsPerSample = 32; fl.nBlockAlign = fl.nChannels * 4; fl.nAvgBytesPerSec = fl.nBlockAlign * fl.nSamplesPerSec;
            CoTaskMemFree(f); f = (WAVEFORMATEX*)CoTaskMemAlloc(sizeof fl); *f = fl;
            hr = c->Initialize(AUDCLNT_SHAREMODE_SHARED, flags | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 0, 0, f, nullptr);
            how = L"Standard";
        }
        if (FAILED(hr)) { CoTaskMemFree(f); if (attempt == 0) continue; return hr; }
        REFERENCE_TIME defP = 0, minP = 0; c->GetDevicePeriod(&defP, &minP);
        if (c3) { WAVEFORMATEX* f2 = nullptr; UINT32 cur = 0; if (SUCCEEDED(c3->GetCurrentSharedModeEnginePeriod(&f2, &cur))) { CoTaskMemFree(f2); period = cur; } else period = (UINT32)(defP * f->nSamplesPerSec / 10000000); }
        else period = (UINT32)(defP * f->nSamplesPerSec / 10000000);
        if (FAILED(hr = c->SetEventHandle(ev))) { CoTaskMemFree(f); return hr; }
        out.p = c.p; c.p = nullptr; fmt = f; (void)capture; return S_OK;
    }
    return E_FAIL;
}

class Engine {
public:
    std::atomic<bool> run{false}, failed{false};
    wstring status, outName, info;
    std::vector<std::unique_ptr<Capture>> caps;
    std::vector<wstring> slotNames;

    bool Start(const std::vector<Dev>& mics, const wstring& outId) {
        Stop(); failed = false; status.clear(); slotNames.clear();
        HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        run = true; G.drops = 0; G.late = 0; G.outExtra = 0;
        main = std::thread([=] { Main(mics, outId, ready); });
        WaitForSingleObject(ready, 5000); CloseHandle(ready);
        return !failed;
    }
    void Stop() {
        run = false;
        if (main.joinable()) main.join();
    }
    ~Engine() { Stop(); }
private:
    std::thread main;

    void Fail(const wstring& s) { status = s; failed = true; }

    void CaptureLoop(Capture* c) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        DWORD ti = 0; HANDLE av = AvSetMmThreadCharacteristicsW(L"Pro Audio", &ti);
        c->client->Start();
        while (run) {
            if (WaitForSingleObject(c->ev, 200) != WAIT_OBJECT_0) continue;
            UINT32 n = 0;
            while (SUCCEEDED(c->cap->GetNextPacketSize(&n)) && n) {
                BYTE* data; UINT32 frames; DWORD flags;
                HRESULT hr = c->cap->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
                if (FAILED(hr)) { failed = true; break; }
                c->fifo->write((float*)data, frames, c->ch, (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0, NowMs());
                Dbg(0, frames, flags, 0);
                c->cap->ReleaseBuffer(frames);
            }
            if (failed) break;
        }
        c->client->Stop();
        if (av) AvRevertMmThreadCharacteristics(av);
        CoUninitialize();
    }

    void Main(std::vector<Dev> mics, wstring outId, HANDLE ready) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        Run(mics, outId, ready);
        SetEvent(ready);
        run = false;
        for (auto& c : caps) if (c->th.joinable()) c->th.join();
        for (auto& c : caps) if (c->ev) CloseHandle(c->ev);
        caps.clear();
        CoUninitialize();
    }

    void Run(const std::vector<Dev>& mics, const wstring& outId, HANDLE ready) {
        Com<IMMDeviceEnumerator> en;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en)))) return Fail(L"Audiosystem nicht verfügbar");
        // Ausgabe
        Com<IMMDevice> od;
        if (outId.empty() || FAILED(en->GetDevice(outId.c_str(), &od))) if (FAILED(en->GetDefaultAudioEndpoint(eRender, eConsole, &od))) return Fail(L"Kein Lautsprecher gefunden");
        { Com<IPropertyStore> ps; PROPVARIANT pv; PropVariantInit(&pv);
          if (SUCCEEDED(od->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR) outName = pv.pwszVal;
          PropVariantClear(&pv); }
        HANDLE oev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        Com<IAudioClient> oc; WAVEFORMATEX* of = nullptr; UINT32 operiod = 480; wstring how;
        if (FAILED(OpenStream(od, false, oc, of, operiod, oev, how))) { CloseHandle(oev); return Fail(L"Lautsprecher lässt sich nicht öffnen"); }
        double orate = of->nSamplesPerSec; int och = of->nChannels; CoTaskMemFree(of);
        info = L"Ausgabe " + outName + L": " + std::to_wstring((int)orate) + L" Hz, Periode " + std::to_wstring(operiod) + L" Frames (" + how + L")\n";
        Com<IAudioRenderClient> rc; oc->GetService(IID_PPV_ARGS(&rc));
        UINT32 obuf = 0; oc->GetBufferSize(&obuf);
        // Mikrofone
        int slot = 0;
        for (auto& m : mics) {
            if (slot >= SLOTS) break;
            auto c = std::make_unique<Capture>(); c->id = m.id; c->name = m.name;
            Com<IMMDevice> d; if (FAILED(en->GetDevice((testLoopback ? outId : m.id).c_str(), &d))) continue;
            c->ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            WAVEFORMATEX* f = nullptr; UINT32 per = 0; wstring h;
            if (FAILED(OpenStream(d, true, c->client, f, per, c->ev, h))) { status += L"Mikro nicht nutzbar: " + m.name + L"\r\n"; continue; }
            c->ch = f->nChannels; c->rate = f->nSamplesPerSec; CoTaskMemFree(f);
            c->periodMs = per * 1000.0 / c->rate;
            info += L"Mikro " + m.name + L": " + std::to_wstring(c->ch) + L" Kanal, " + std::to_wstring((int)c->rate) + L" Hz, Periode " + std::to_wstring(per) + L" Frames (" + h + L")\n";
            c->client->GetService(IID_PPV_ARGS(&c->cap));
            c->fifoCh = std::min({c->ch, MAXCH, SLOTS - slot}); c->slot0 = slot;
            c->fifo.reset(new Fifo); c->fifo->init(c->fifoCh, c->rate, orate, 1.5, c->periodMs);
            for (int k = 0; k < c->fifoCh; k++) {
                c->hp[k].init(orate);
                wstring nm = m.name; size_t a = nm.find(L'('), b = nm.rfind(L')');
                if (a != wstring::npos && b != wstring::npos && b > a) nm = nm.substr(a + 1, b - a - 1);
                while (!nm.empty() && nm.back() == L' ') nm.pop_back();
                if (nm.size() > 26) nm = nm.substr(0, 25) + L"…";
                slotNames.push_back(c->fifoCh > 1 ? nm + L", Kanal " + std::to_wstring(k + 1) : nm);
            }
            slot += c->fifoCh;
            caps.push_back(std::move(c));
        }
        if (caps.empty()) { CloseHandle(oev); return Fail(mics.empty() ? L"Kein Mikrofon ausgewählt" : L"Kein Mikrofon nutzbar"); }
        double capMs = 0; for (auto& c : caps) capMs = std::max(capMs, c->periodMs);
        G.capMs = (float)capMs;
        for (auto& c : caps) { Capture* p = c.get(); c->th = std::thread([this, p] { CaptureLoop(p); }); }
        SetEvent(ready);

        // Ausgabeschleife
        DWORD ti = 0; HANDLE av = AvSetMmThreadCharacteristicsW(L"Pro Audio", &ti);
        static float tmp[MAXCH][MAXBLOCK]; static float mixL[MAXBLOCK], mixR[MAXBLOCK], mono[MAXBLOCK];
        Reverb* rev = new Reverb; rev->init(orate); Limiter* lim = new Limiter; lim->init(orate);
        int extra = 0; std::vector<double> lateT;
        { BYTE* d; if (SUCCEEDED(rc->GetBuffer(operiod, &d))) { memset(d, 0, operiod * och * 4); rc->ReleaseBuffer(operiod, 0); } }
        oc->Start();
        double lastEv = NowMs(), periodMs = operiod * 1000.0 / orate;
        // Latenzmessung
        long long framesOut = 0, burstAt = -1; int mRound = 0; std::vector<double> mRes; double noise = 0; long long nextBurst = 0;
        while (run && !failed) {
            if (WaitForSingleObject(oev, 200) != WAIT_OBJECT_0) continue;
            double now = NowMs();
            if (now - lastEv > periodMs * 1.8 + 1) {          // zu spaet aufgewacht -> Reserve erhoehen
                G.late++; lateT.push_back(now);
                while (!lateT.empty() && now - lateT.front() > 10000) lateT.erase(lateT.begin());
                if (lateT.size() >= 3 && extra < 3) { extra++; lateT.clear(); }
            }
            lastEv = now;
            UINT32 pad = 0; if (FAILED(oc->GetCurrentPadding(&pad))) { failed = true; break; }
            int target = (int)operiod * (1 + extra);
            int n = std::min<int>({target - (int)pad, (int)(obuf - pad), MAXBLOCK});
            if (n <= 0) continue;
            Dbg(1, pad, n, caps.empty() ? 0.f : (float)caps[0]->fifo->fill());
            float* out; if (FAILED(rc->GetBuffer(n, (BYTE**)&out))) { failed = true; break; }
            std::fill(mono, mono + n, 0.f);
            float vols[SLOTS]; for (int s = 0; s < SLOTS; s++) vols[s] = G.vol[s];
            float master = G.master, rv = G.reverb; float sig[MAXBLOCK] = {};
            bool meas = G.measuring;
            if (G.measureReq.exchange(false)) { meas = true; G.measuring = true; mRound = 0; mRes.clear(); burstAt = -1; nextBurst = framesOut + (long long)(orate * 0.3); noise = 0; }
            int drops = 0; float fifoMax = 0;
            for (auto& c : caps) {
                c->fifo->read(tmp, n, now);
                drops += c->fifo->drops; fifoMax = std::max(fifoMax, (float)c->fifo->fillMs);
                for (int k = 0; k < c->fifoCh; k++) {
                    int s = c->slot0 + k; float g = vols[s], pk = 0;
                    for (int i = 0; i < n; i++) {
                        float x = c->hp[k].run(tmp[k][i]);
                        pk = std::max(pk, fabsf(x));
                        if (meas) sig[i] = std::max(sig[i], fabsf(x));
                        mono[i] += x * g;
                    }
                    if (pk > G.peak[s]) G.peak[s] = pk;
                }
            }
            G.drops = drops; G.fifoMs = fifoMax; G.outExtra = extra; G.outMs = (float)((1 + extra) * periodMs);
            for (int i = 0; i < n; i++) {
                float x = mono[i] * master * 1.5f, wl, wr;
                rev->run(x, wl, wr);
                float L = x + wl * rv * 3, R = x + wr * rv * 3;
                lim->run(L, R);
                if (meas) L = R = 0;
                mixL[i] = L; mixR[i] = R;
            }
            G.howl = (bool)lim->howl;
            if (meas) {   // Piepton ausgeben und Ankunft im Mikro suchen
                for (int i = 0; i < n; i++) {
                    long long t = framesOut + i;
                    if (burstAt < 0 && t < nextBurst) noise = std::max(noise * 0.9995, (double)sig[i]);
                    if (burstAt < 0 && t == nextBurst) burstAt = t;
                    if (burstAt >= 0) {
                        long long k = t - burstAt; double len = orate * 0.02;
                        if (k < len) { double env = std::min(1.0, std::min(k, (long long)len - k) / (orate * 0.002)); mixL[i] = mixR[i] = (float)(0.35 * env * sin(6.283185307 * 1000 * k / orate)); }
                        double thr = std::max(0.006, noise * 4);
                        if (k > 0 && sig[i] > thr) { mRes.push_back(k * 1000.0 / orate); burstAt = -1; mRound++; nextBurst = t + (long long)(orate * 0.5); noise = 0; }
                        else if (k > orate * 0.5) { burstAt = -1; mRound++; nextBurst = t + (long long)(orate * 0.3); noise = 0; }
                    }
                }
                if (mRound >= 6) {
                    std::sort(mRes.begin(), mRes.end());
                    G.measResult = mRes.size() >= 3 ? (float)mRes[mRes.size() / 2] : -1.f; G.measuring = false;
                }
            }
            for (int i = 0; i < n; i++)
                for (int c = 0; c < och; c++) out[i * och + c] = och == 1 ? 0.5f * (mixL[i] + mixR[i]) : c == 0 ? mixL[i] : c == 1 ? mixR[i] : 0.f;
            rc->ReleaseBuffer(n, 0);
            framesOut += n;
        }
        oc->Stop(); delete rev; delete lim; CloseHandle(oev);
        if (av) AvRevertMmThreadCharacteristics(av);
    }
};

