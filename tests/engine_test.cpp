// Gusherz engine tests: python tools/run_tests.py. Prints what it measures and fails on what must hold.
#include "../src/gz_engine.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <vector>
using namespace gz;
using V = std::vector<float>;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Out { V l, r; };
static Out run(Engine& e, const Settings& s, const V& l, const V& r, int block = 128, std::function<void(size_t, Settings&)> move = nullptr)
{
    Out o; o.l.resize(l.size()); o.r.resize(l.size());
    Settings now = s;
    for (size_t at = 0; at < l.size(); at += size_t(block)) { const int n = int(std::min(l.size() - at, size_t(block))); if (move) move(at, now); e.process(now, &l[at], &r[at], &o.l[at], &o.r[at], n); }
    return o;
}
static float rms(const V& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += double(x[i]) * x[i]; return float(std::sqrt(s / double(b - a))); }
static float db(float x) { return 20 * std::log10(std::max(x, 1e-12f)); }
static size_t peakAt(const V& x, size_t a, size_t b) { size_t k = a; for (size_t i = a; i < b; i++) if (std::fabs(x[i]) > std::fabs(x[k])) k = i; return k; }
static float amp(const V& x, float f, float sr, size_t a, size_t b) { double c = 0, s = 0; for (size_t i = a; i < b; i++) { const double p = 6.283185307 * f * double(i) / sr; c += x[i] * std::cos(p); s += x[i] * std::sin(p); } return float(2 * std::sqrt(c * c + s * s) / double(b - a)); }
static V tone(float f, float a, float sec, float total, float sr) { V x(size_t(total * sr), 0.f); for (size_t i = 0; i < size_t(sec * sr); i++) { const float t = i / sr; x[i] = a * std::sin(6.2831853f * f * t) * std::min(1.f, std::min(t, sec - t) / .01f); } return x; }
static V pluck(float f, float total, float sr) { V x(size_t(total * sr), 0.f); for (size_t i = 0; i < x.size(); i++) { const float t = i / sr; float y = 0; for (int h = 1; h < 14; h++) y += std::sin(6.2831853f * f * h * t) / h * std::exp(-t * (3 + 1.5f * h)); x[i] = .35f * y * std::min(1.f, t / .001f); } return x; }

int main()
{
    const float sr = 48000;
    Engine e; e.prepare(sr);
    Settings plain; plain.depth = 0; plain.oil = 0; plain.grit = 0; plain.tone = .5f; plain.dry = 0; plain.wet = 1; plain.feedback = 0; plain.space = .5f; plain.timeL = .4f; plain.timeR = .3f;

    std::printf("off and dry\n");
    { const V x = pluck(220, 1, sr), z = pluck(331, 1, sr); Settings s = plain; s.on = false; e.prepare(sr); Out o = run(e, s, x, z); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max({m, std::fabs(o.l[i] - x[i]), std::fabs(o.r[i] - z[i])}); check(m == 0, "switched off: the input, bit for bit");
      s = plain; s.dry = 1; s.wet = 0; e.prepare(sr); o = run(e, s, x, z); m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(o.l[i] - x[i])); check(m == 0, "Wet 0, Dry 100: the input, bit for bit"); }

    std::printf("times\n");
    for (float t : {.03f, .15f, .4f, 1.f, 2.f})
    { V x(size_t(3 * sr), 0.f); for (int i = 0; i < 48; i++) x[100 + i] = .3f * std::sin(3.14159f * i / 48); Settings s = plain; s.timeL = t; s.timeR = t * .75f; e.prepare(sr); Out o = run(e, s, x, x);
      const float a = (peakAt(o.l, 0, x.size()) - 124) / sr, b = (peakAt(o.r, 0, x.size()) - 124) / sr;
      std::printf("  L %.1f ms -> %.1f, R %.1f -> %.1f\n", t * 1e3, a * 1e3, s.timeR * 1e3, b * 1e3); check(std::fabs(a - t) < .0012f && std::fabs(b - s.timeR) < .0012f, "within 1.2 ms"); }

    std::printf("decay: a 500 Hz burst, 250 ms, both lines\n");
    for (float f : {.38f, .7f, .9f, 1.f})
    { const V x = tone(500, .2f, .2f, 12, sr); Settings s = plain; s.feedback = f; s.timeL = s.timeR = .25f; e.prepare(sr); Out o = run(e, s, x, x);
      const float a = db(rms(o.l, size_t(.25f * sr), size_t(.5f * sr))), b = db(rms(o.l, size_t(1.25f * sr), size_t(1.5f * sr))), c = db(rms(o.l, size_t(11.25f * sr), size_t(11.5f * sr)));
      std::printf("  Feedback %.0f: 1st %.1f dB, 5th %.1f, 45th %.1f\n", f * 100, a, b, c); if (f == 1) check(std::fabs(b - c) < .1f, "endless: neither fades nor grows"); }

    std::printf("endless with a lot laid on top, everything moving\n");
    { V x = pluck(110, 60, sr); for (size_t i = 0; i < x.size(); i++) x[i] = .5f * std::sin(6.2831853f * (110 + 40 * (i / 24000 % 7)) * i / sr); Settings s = plain; s.feedback = 1; s.depth = .8f; s.grit = .9f; s.space = 1; s.oil = 1; e.prepare(sr); Out o = run(e, s, x, x); float m = 0; for (float v : o.l) m = std::max(m, std::fabs(v)); std::printf("  peak after 60 s: %.2f\n", m); check(m < .96f && std::isfinite(m), "stays below full scale"); }

    std::printf("wobble: peak bend of a 1 kHz tone in cents (Depth 34 / 70 / 100)\n");
    for (float rate : {.2f, .8f, 3.f, 8.f})
    { std::printf("  Rate %.1f:", rate); for (float dep : {.34f, .7f, 1.f}) { const V x = tone(1000, .1f, 7.9f, 8, sr); Settings s = plain; s.depth = dep; s.rate = rate; s.oil = .4f; e.prepare(sr); Out o = run(e, s, x, x);
        float lo = 1e9f, hi = 0, prev = 0; double last = 0; int k = 0; double acc = 0; for (size_t i = size_t(sr); i < size_t(7.5f * sr); i++) { if (prev < 0 && o.l[i] >= 0) { const double t = i - o.l[i] / (o.l[i] - prev); if (last > 0) { acc += t - last; if (++k == 16) { const float f = float(16 * sr / acc); lo = std::min(lo, f); hi = std::max(hi, f); k = 0; acc = 0; } } last = t; } prev = o.l[i]; }
        std::printf("  %+.0f/%+.0f", 1200 * std::log2(lo / 1000), 1200 * std::log2(hi / 1000)); } std::printf("\n"); }

    std::printf("tone: first repeat, dB at 100 / 250 / 1k / 3k / 6k Hz\n");
    for (int v = 0; v < 4; v++) for (float t : {0.f, .54f, 1.f})
    { std::printf("  voice %d Tone %3.0f:", v, t * 100); for (float f : {100.f, 250.f, 1000.f, 3000.f, 6000.f}) { const V x = tone(f, .05f, 1.9f, 2, sr); Settings s = plain; s.voice = v; s.tone = t; s.grit = .2f; s.timeL = .1f; e.prepare(sr); Out o = run(e, s, x, x); std::printf(" %6.1f", db(amp(o.l, f, sr, size_t(sr), size_t(1.8f * sr)) / .05f)); } std::printf("\n"); }

    std::printf("grit: 220 Hz at -12 dB, level and harmonics 2..5 against the 1st\n");
    for (float gr : {0.f, .32f, .6f, 1.f})
    { const V x = tone(220, .25f, 1.9f, 2, sr); Settings s = plain; s.grit = gr; s.tone = .7f; s.timeL = .1f; e.prepare(sr); Out o = run(e, s, x, x); const size_t a = size_t(sr), b = size_t(1.8f * sr); const float h1 = amp(o.l, 220, sr, a, b); std::printf("  Grit %3.0f: %5.1f dB |", gr * 100, db(rms(o.l, a, b) / rms(x, a, b))); for (int h = 2; h < 6; h++) std::printf(" %6.1f", db(amp(o.l, 220.f * h, sr, a, b) / h1)); std::printf("\n"); }

    std::printf("routes: when an impulse at the left input comes back\n");
    for (int r = 0; r < 3; r++) for (float sp : {0.f, .25f, .4f, .5f})
    { if (r && sp != 0.f && sp != .5f) continue; V x(size_t(1.2f * sr), 0.f), z(x.size(), 0.f); for (int i = 0; i < 48; i++) x[100 + i] = .3f * std::sin(3.14159f * i / 48); Settings s = plain; s.route = r; s.space = sp; s.timeL = .2f; s.timeR = .35f; s.feedback = .7f; e.prepare(sr); Out o = run(e, s, x, z);
      std::printf("  route %d Space %.2f:", r, sp); for (int k = 1; k < 23; k++) { const size_t a = size_t((k * .05f - .02f) * sr), b = a + size_t(.04f * sr); const float l = rms(o.l, a, b), q = rms(o.r, a, b); if (std::max(l, q) > 5e-4f) std::printf(" %d:%s", k * 50, l > 3 * q ? "L" : q > 3 * l ? "R" : "C"); } std::printf("\n"); }

    std::printf("blocks\n");
    { V x = pluck(147, 3, sr); Settings s; s.feedback = .6f; s.space = .8f; s.depth = .6f; s.voice = Vintage; e.prepare(sr); Out a = run(e, s, x, x, 512); e.prepare(sr); Out b = run(e, s, x, x, 37); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(a.l[i] - b.l[i])); check(m < 1e-6f, "block size does not change the sound"); }

    std::printf("clicks: turning things while a soft sine plays (largest second difference against standing still)\n");
    { const V x = tone(200, .2f, 3.9f, 4, sr); auto rough = [&](std::function<void(size_t, Settings&)> mv) { Settings s = plain; s.dry = .5f; s.wet = .5f; s.feedback = .5f; s.depth = .2f; e.prepare(sr); Out o = run(e, s, x, x, 128, mv); float m = 0; for (size_t i = size_t(sr); i < size_t(3.8f * sr); i++) m = std::max(m, std::fabs(o.l[i] - 2 * o.l[i - 1] + o.l[i - 2])); return m; };
      const float base = rough(nullptr); auto step = [&](const char* n, std::function<void(Settings&, int)> f) { const float m = rough([&](size_t at, Settings& s) { f(s, int(at / 12000)); }); std::printf("  %-9s x%.1f\n", n, m / base); check(m < 20 * base, n); };
      step("time", [](Settings& s, int k) { s.timeL = k & 1 ? .2f : .45f; }); step("space", [](Settings& s, int k) { s.space = (k % 5) * .25f; }); step("route", [](Settings& s, int k) { s.route = k % 3; }); step("voice", [](Settings& s, int k) { s.voice = k % 3; });      // not Vintage: its grain is meant to be rough
     
      { int last = 0; step("preset", [&e, &last](Settings& s, int k) { if (k == last) return; last = k; e.reset(); s.timeL = k & 1 ? .2f : .45f; s.dry = k & 1 ? 0 : .5f; s.route = k % 3; s.wet = k & 1 ? 1 : .5f; }); }
      step("hold", [](Settings& s, int k) { s.hold = k & 1; }); step("on", [](Settings& s, int k) { s.on = k & 1; }); step("tone", [](Settings& s, int k) { s.tone = k & 1; }); step("grit", [](Settings& s, int k) { s.grit = k & 1; }); step("feedback", [](Settings& s, int k) { s.feedback = k & 1; });
      e.prepare(sr); }

    std::printf("anything at all, at four sample rates\n");
    { uint32_t q = 7; auto rnd = [&] { q = q * 1664525u + 1013904223u; return (q >> 8) / 16777216.f; }; float worst = 0; bool fine = true;
      for (float rate : {22050.f, 44100.f, 48000.f, 96000.f}) { Engine z; z.prepare(rate); Settings s; V l(256), r(256), a(256), b(256);
        for (int k = 0; k < 3000; k++) { if (k % 7 == 0) { s = Settings(); s.tone = rnd(); s.grit = rnd(); s.feedback = rnd() * 1.3f > 1 ? 1 : rnd(); s.space = rnd(); s.oil = rnd(); s.depth = rnd(); s.rate = .1f + 12 * rnd(); s.timeL = .03f + rnd() * 1.97f; s.timeR = .03f + rnd() * .3f; s.voice = int(rnd() * 4); s.route = int(rnd() * 3); s.on = rnd() > .1f; s.hold = rnd() > .8f; s.slip = rnd(); s.drag = rnd(); s.leak = rnd(); s.spark = rnd(); s.flood = rnd(); s.swap = rnd(); s.gear = int(rnd() * 3); if (rnd() > .5f) z.snap(); }
          for (int i = 0; i < 256; i++) { l[i] = (rnd() * 2 - 1) * (k % 50 == 0 ? 8.f : .7f); r[i] = k % 91 == 0 && i == 3 ? NAN : l[i] * .5f; }
          s.dry = 0; s.wet = 1; const bool on = s.on; z.process(s, l.data(), r.data(), a.data(), b.data(), 1 + int(rnd() * 255)); if (on) for (int i = 0; i < 1; i++) { fine = fine && std::isfinite(a[i]) && std::isfinite(b[i]); } for (float v : a) { fine = fine && std::isfinite(v); if (on && k % 7 > 3) worst = std::max(worst, std::fabs(v)); } } }
      std::printf("  loudest repeat %.2f\n", worst); check(fine, "always finite"); }

    std::printf("it ends\n");
    { const V x = pluck(147, 40, sr); Settings s; s.feedback = .9f; s.space = 1; s.oil = 1; s.flood = 1; s.grit = 1; s.spark = 1; s.voice = Vintage; e.prepare(sr); Out o = run(e, s, x, x); const float a = db(rms(o.l, size_t(2 * sr), size_t(3 * sr))), b = db(rms(o.l, size_t(38 * sr), size_t(39 * sr))); std::printf("  Feedback 90, all bends up: %.0f dB at 2 s, %.0f dB at 38 s\n", a, b); check(b < a - 25, "a long tail still dies"); }

    std::printf("speed (this computer, one core)\n");
    { V x = pluck(147, 20, sr); for (int k = 0; k < 2; k++) { Settings s; if (k) { s.space = 1; s.swap = .5f; s.flood = .5f; s.feedback = 1; s.spark = .4f; s.voice = Vintage; } e.prepare(sr); const auto t = std::chrono::steady_clock::now(); run(e, s, x, x); const double d = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); std::printf("  %s: %.2f %%\n", k ? "everything on" : "defaults", d / 20 * 100); } }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
