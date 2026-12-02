#include "dsp.h"
#include <cstdio>
#include <vector>
#include <random>
#include <cstdlib>
// Simuliert Mikro- und Lautsprechertakt mit Drift + Jitter; prueft Aussetzer, Pufferlatenz, Tonhoehe.
static Fifo f; static float out[MAXCH][MAXBLOCK];
static int bad = 0;
static void sim(double inR, double outR, double ppm, double inMs, double outMs, double jit, double secs, double maxFill, int maxDrops) {
    f.init(2, inR, outR, 1.5, inMs);
    std::mt19937 g(1); std::uniform_real_distribution<double> u(0, jit);
    int inN = (int)(inR * inMs / 1000), outN = (int)(outR * outMs / 1000);
    double ti = 0, to = 0.0003, ni = 0, no = to; long long s = 0;
    std::vector<float> b(inN * 2), rec; int wd = 0, cnt = 0; bool warm = false; double sum = 0;
    while (to < secs) {
        if (ni <= no) {
            for (int i = 0; i < inN; i++, s++) { b[2 * i] = (float)sin(6.283185307179586 * 440 * s / inR); b[2 * i + 1] = 0; }
            f.write(b.data(), inN, 2, false, ni * 1000);
            ti += inN / inR * (1 + ppm * 1e-6); ni = ti + u(g);
        } else {
            f.read(out, outN, no * 1000); to += outN / outR; no = to + u(g);
            if (to > 10) {
                if (!warm) { warm = true; wd = f.drops; }
                static int ld = 0; if (false && f.drops != ld) { ld = f.drops; printf("  Aussetzer bei %.1fs, Reserve %.1f ms\n", to, f.margin); }
                sum += f.fillMs; cnt++; rec.insert(rec.end(), out[0], out[0] + outN);
                for (int i = 0; i < outN; i++) if (out[1][i] != 0) bad++;
            }
        }
    }
    int z = 0; for (size_t i = 1; i < rec.size(); i++) if (rec[i - 1] < 0 && rec[i] >= 0) z++;
    double hz = z / (rec.size() / outR); int d = f.drops - wd;
    bool ok = sum / cnt <= maxFill && d <= maxDrops && fabs(hz - 440) < 1.5; if (!ok) bad++;
    printf("%s in %.0f/%.1fms out %.0f/%.1fms drift %+.0fppm jitter %.1fms: Puffer %.2f ms, Aussetzer %d (Einlauf %d), Ton %.2f Hz\n",
        ok ? "OK  " : "FAIL", inR, inMs, outR, outMs, ppm, jit * 1000, sum / cnt, d, wd, hz);
}
int main() {
    sim(48000, 48000, 0, 10, 10, .0005, 120, 14, 0);
    sim(48000, 48000, 200, 10, 10, .0005, 300, 14, 2);
    sim(48000, 48000, -200, 10, 10, .0005, 300, 14, 2);
    sim(44100, 48000, 100, 10, 10, .001, 300, 14, 2);
    sim(48000, 48000, 100, 10, 2.6667, .0005, 300, 14, 2);
    sim(48000, 44100, -100, 3, 3, .0003, 300, 8, 2);
    sim(48000, 48000, 50, 10, 10, .004, 300, 20, 4);
    static Limiter l; l.init(48000); float mx = 0; bool h = false; double late = 0;
    for (int i = 0; i < 48000; i++) {
        float x = 20 * (float)sin(i * .3), y = x; l.run(x, y); mx = std::max(mx, fabsf(x));
        if (l.howl) h = true; if (i > 32000 && i < 36000) late = std::max(late, (double)fabs(x));
    }
    printf("Begrenzer max %.2f, Pfeifschutz %d, danach %.3f\n", mx, h, late); if (mx > .96 || !h || late > .2) bad++;
    l.init(48000); h = false;
    for (int i = 0; i < 480000; i++) { float x = 1.2f * (float)sin(i * .03), y = x; l.run(x, y); if (l.howl) h = true; }
    if (h) { bad++; puts("FAIL lauter Gesang loest Pfeifschutz aus"); }
    static Reverb r; r.init(48000); double tail = 0, pk = 0;
    for (int i = 0; i < 480000; i++) { float a, b; r.run(i ? 0.f : 1.f, a, b); pk = std::max(pk, (double)fabs(a)); if (i > 384000) tail = std::max(tail, (double)fabs(a)); }
    printf("Hall Spitze %.4f, Ende %.2e\n", pk, tail); if (tail > 1e-4 || pk > 1) bad++;
    puts(bad ? "FEHLER" : "ALLE TESTS OK"); return bad != 0;
}
