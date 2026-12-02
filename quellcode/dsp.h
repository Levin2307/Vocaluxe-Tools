// Echtzeit-Bausteine: FIFO mit Taktausgleich, Hall, Begrenzer. Keine Windows-Abhaengigkeit (testbar).
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

const int MAXCH = 4;          // Kanaele pro Aufnahmegeraet
const int MAXBLOCK = 4096;

// Ein Schreiber (Aufnahme-Thread), ein Leser (Ausgabe-Thread), ohne Locks.
struct Fifo {
    static const uint32_t N = 1 << 15;
    float d[N][MAXCH];
    std::atomic<uint32_t> w{0};
    int ch = 1; double rate = 48000, outRate = 48000;
    // nur Leser:
    uint32_t r = 0; double frac = 0, corr = 0, margin = 1.5, marginBase = 1.5, minFill = 1e9, sinceDrop = 0, fade = 0;
    double runTime = 0; bool primed = false; int winLeft = 0;
    std::atomic<double> stamp{0}; double inPeriod = 10, minAge = 1e9, maxAge = 0;   // ms
    std::atomic<int> drops{0}; std::atomic<float> fillMs{0};

    void init(int c, double inRate, double oRate, double marginMs, double inPeriodMs) {
        memset(d, 0, sizeof d); inPeriod = inPeriodMs; stamp = 0; minAge = 1e9; maxAge = 0; ch = c; rate = inRate; outRate = oRate;
        margin = marginBase = marginMs; w = 0; r = 0; primed = false;
        frac = corr = sinceDrop = fade = runTime = 0; minFill = 1e9; winLeft = 0; drops = 0; fillMs = 0;
    }
    void write(const float* s, int frames, int srcCh, bool silent, double nowMs) {
        uint32_t p = w.load(std::memory_order_relaxed);
        for (int i = 0; i < frames; i++, p++)
            for (int c = 0; c < ch; c++) d[p & (N - 1)][c] = silent ? 0.f : s[i * srcCh + c];
        stamp = nowMs;
        w.store(p, std::memory_order_release);
    }
    double fill() const { return (double)(int32_t)(w.load(std::memory_order_acquire) - r) - frac; }

    // Liefert n Frames (Ausgaberate), out[c][i]. Regelt den Vorrat auf das sichere Minimum.
    void read(float out[MAXCH][MAXBLOCK], int n, double nowMs) {
        double step = rate / outRate, need = n * step + 4, ms = rate / 1000;
        for (int c = 0; c < ch; c++) std::fill(out[c], out[c] + n, 0.f);
        double f = fill(), age = nowMs - stamp;
        minAge = std::min(minAge, age); maxAge = std::max(maxAge, age);
        if (!primed) {
            if (f < need + margin * ms) return;
            restart(need + margin * ms); primed = true;
        } else if (f > need + (margin + 30) * ms) {      // weit hinterher (z.B. Haenger): sofort aufholen
            restart(need + margin * ms);
        }
        double st = step * (1 + corr), fadeStep = 1.0 / (0.002 * outRate);
        for (int i = 0; i < n; i++) {
            if ((int32_t)(w.load(std::memory_order_acquire) - r) < 4) {
                primed = false; drops++; margin = runTime < 3 ? std::min(margin + 0.5, marginBase + 2) : std::min(margin + std::max(1.0, 0.5 * inPeriod), marginBase + 15); sinceDrop = 0;
                return;
            }
            fade = std::min(1.0, fade + fadeStep);
            float t = (float)frac;
            for (int c = 0; c < ch; c++) {               // kubische Interpolation
                float a = d[(r - 1) & (N - 1)][c], b = d[r & (N - 1)][c], e = d[(r + 1) & (N - 1)][c], g = d[(r + 2) & (N - 1)][c];
                float c1 = .5f * (e - a), c2 = a - 2.5f * b + 2 * e - .5f * g, c3 = .5f * (g - a) + 1.5f * (b - e);
                out[c][i] = (float)fade * (((c3 * t + c2) * t + c1) * t + b);
            }
            frac += st; uint32_t k = (uint32_t)frac; r += k; frac -= k;
        }
        double after = fill();
        minFill = std::min(minFill, after - 4);
        fillMs = (float)(0.9 * fillMs + 0.1 * after / ms);
        winLeft -= n; sinceDrop += n / outRate; runTime += n / outRate;
        if (winLeft <= 0) {
            bool flip = maxAge - minAge > 0.6 * inPeriod;
            // Pakete kommen nur knapp vor dem Lesen an: bald wechselt die Phase und ein ganzes
            // Paket fehlt -> vorher unhoerbar langsam einen Paketvorrat aufbauen.
            bool danger = !flip && minAge < std::min(2.0, 0.3 * inPeriod);
            double err = minFill / ms - margin - (danger ? inPeriod : 0);   // >0: zu viel Vorrat
            minAge = 1e9; maxAge = 0;
            corr = std::max(-0.004, std::min(0.004, err * 0.0008));
            minFill = 1e9; winLeft = (int)(outRate * 0.4);
            if (sinceDrop > 20 && margin > marginBase) { margin = std::max(marginBase, margin - 0.5); sinceDrop = 15; }
        }
    }
private:
    void restart(double keep) {
        double f = fill();
        if (f > keep) { r += (uint32_t)(f - keep); frac = 0; }
        minFill = 1e9; winLeft = (int)(outRate * 0.4); corr = 0; fade = 0;
    }
};

// Freeverb-artiger Stereohall
struct Reverb {
    float comb[2][4][4000], ap[2][2][1300], lp[2][4]; int cl[2][4], al[2][2], ci[2][4], ai[2][2];
    void init(double rate) {
        memset(this, 0, sizeof *this);
        const int C[4] = {1557, 1617, 1491, 1422}, A[2] = {556, 225};
        double k = std::min(rate, 96000.0) / 44100;
        for (int s = 0; s < 2; s++) {
            for (int i = 0; i < 4; i++) cl[s][i] = std::min(4000, (int)((C[i] + s * 23) * k));
            for (int i = 0; i < 2; i++) al[s][i] = std::min(1300, (int)((A[i] + s * 23) * k));
        }
    }
    void run(float x, float& L, float& R) {
        float o[2];
        for (int s = 0; s < 2; s++) {
            float y = 0;
            for (int i = 0; i < 4; i++) {
                float& v = comb[s][i][ci[s][i]]; y += v;
                lp[s][i] = v * .7f + lp[s][i] * .3f; v = x * .06f + lp[s][i] * .84f + 1e-20f;
                if (++ci[s][i] >= cl[s][i]) ci[s][i] = 0;
            }
            for (int i = 0; i < 2; i++) {
                float& v = ap[s][i][ai[s][i]]; float b = v; v = y + b * .5f; y = b - y;
                if (++ai[s][i] >= al[s][i]) ai[s][i] = 0;
            }
            o[s] = y;
        }
        L = o[0]; R = o[1];
    }
};

// Hochpass 90 Hz gegen Griffgeraeusche und Brummen
struct HighPass {
    float b0, b1, b2, a1, a2, z1, z2;
    void init(double rate) {
        double w = 2 * 3.14159265358979 * 90 / rate, al = sin(w) / 1.41421356, c = cos(w), a0 = 1 + al;
        b0 = b2 = (float)((1 + c) / 2 / a0); b1 = (float)(-(1 + c) / a0);
        a1 = (float)(-2 * c / a0); a2 = (float)((1 - al) / a0); z1 = z2 = 0;
    }
    float run(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y + 1e-20f; return y; }
};

// Begrenzer ohne Vorausschau (0 ms Verzoegerung) + Pfeifschutz:
// dauerhaft starke Begrenzung = Rueckkopplung -> Pegel fuer ~2 s deutlich absenken.
struct Limiter {
    double env, duck, hot, rate, att, rel; std::atomic<bool> howl{false};
    void init(double r) {
        rate = r; env = hot = 0; duck = 1; howl = false;
        att = 1 - exp(-1 / (0.0005 * r)); rel = exp(-1 / (0.08 * r));
    }
    void run(float& L, float& R) {
        double p = std::max(fabs(L), fabs(R));
        env = p > env ? env + (p - env) * att : env * rel;
        if (env > 2.0) hot += 1 / rate; else hot = std::max(0.0, hot - 4 / rate);
        if (hot > 0.6) { duck = 0.03; hot = 0; howl = true; }
        double g = (env > 0.8 ? 0.8 / env : 1) * duck;
        duck = std::min(1.0, duck + 1.5 * (duck + 0.05) / rate);
        if (duck > 0.95) howl = false;
        L = clip((float)(L * g)); R = clip((float)(R * g));
    }
private:
    static float clip(float x) { return std::max(-.95f, std::min(.95f, x)); }
};
