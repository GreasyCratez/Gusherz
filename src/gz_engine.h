// gz_engine.h - the oil can delay inside Gusherz. No host code in here, so the tests can run it alone.
//
// An oil can delay stores sound as electric charge on a spinning, oily disc. That gives it four habits, and each has a part here:
//   the disc is never quite round      -> profile(): the wobble is the shape of one disc, the same at every turn, plus a slow slipping belt
//   the wiper smears what it reads     -> Smear: short all-passes in the loop, so every repeat is more liquid than the last
//   old charge is not wiped clean      -> a faint ghost from the disc's next turn (Oil), a flood of it on the BENT page
//   the disc stores little treble and
//   overloads softly                   -> emphasis > soft clip > the opposite emphasis > low-pass, once per repeat
//
// Signal flow, per line (there are two, L and R):
//   disc -> read head (wobble) -> [Space: diffuser] -> smear -> high-pass -> grit -> low-pass = the repeat
//   the repeat -> feedback matrix (Route) -> + input -> soft ceiling -> disc
//   the repeat -> body tone -> width -> level governor -> Wet
// At full feedback (or with Tap held) the loop is fed from a second, still head that reads the disc bit for bit: the sound neither
// fades nor grows, and new sound is laid on top.
//
// MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gc_memory.h"

namespace gz {

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; }      // a NaN becomes hi
inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
inline float smooth(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }
inline float soft(float x) { return x / std::sqrt(1 + x * x); }
// straight up to `knee`, then bends towards knee + room
inline float ceiling(float x, float knee, float room)
{
    const float a = std::fabs(x);
    return a < knee ? x : std::copysign(knee + room * soft((a - knee) / room), x);
}
inline float sine(float ph)                                                                         // ph in turns
{
    float x = (ph - std::floor(ph)) * 2 - 1;
    float y = -4 * x * (1 - std::fabs(x));
    return y + .225f * (y * std::fabs(y) - y);
}

enum Voice { Gusher, Modern, Organ, Vintage };
enum Route { Mono, Miso, Stereo };
enum Gear { Back, Half, Double };

struct Settings                      // plain values, filled in once per block by the plugin
{
    float level = 1, dry = 1, wet = .5f;
    float rate = .9f, depth = .3f;                    // Hz, 0..1
    float tone = .55f, grit = .3f, feedback = .35f;
    float space = .5f, oil = .4f;
    float timeL = .38f, timeR = .285f;                // seconds
    int voice = Gusher, route = Stereo;
    bool on = true, hold = false;
    // bends, 0..1
    float slip = 0, drag = 0, leak = 0, spark = 0, flood = 0, swap = 0;
    int gear = Back;
};

// What each voice does to the common path. Gusher = the stereo pedal; the others = the three positions of the first one.
struct VoiceSpec { float top, low, drive, smear, grain, wobble, bodyHz, bodyGain, trim; };
inline const VoiceSpec& spec(int v)
{
    static const VoiceSpec s[4] = {
        //          top   low  drive smear grain wobble body  gain  trim
        /*Gusher */ {1.00f,  35, 1.0f, .55f, .00f, 1.00f, 1150, .18f, 1.0f},
        /*Modern */ { .78f,  70, 1.3f, .80f, .02f, 1.10f,  950, .38f, 1.0f},
        /*Organ  */ { .70f,  60, 1.1f, 1.0f, .02f, 1.55f,  720, .34f, 1.0f},
        /*Vintage*/ { .55f, 150, 3.4f, .70f, .42f, 1.20f, 1250, .60f, 1.0f},
    };
    return s[v & 3];
}
constexpr float kOrganTime = .211f;                   // the Organ voice's fixed time

struct AllPass
{
    std::vector<float> b; int n = 1, i = 0;
    void size(int len) { n = std::max(1, len); b.assign((size_t)n, 0.f); i = 0; }
    void clear() { std::fill(b.begin(), b.end(), 0.f); }
    float run(float x, float g)
    {
        const float d = b[(size_t)i], v = x - g * d;
        b[(size_t)i] = v;
        if (++i == n) i = 0;
        return d + g * v;
    }
};

class Engine
{
public:
    static constexpr int kChunk = 16;
    static constexpr float kMaxTime = 2.0f;

    void prepare(float rate)
    {
        sr = clampf(rate, 8000, 384000);
        size_t n = 1;
        while (n < size_t(sr * 3.05f)) n <<= 1;       // the longest look back: Flood reads 1.31 x 2 s, Swap 2 s + 0.8 s
        mask = n - 1;
        static const float sm[2][3] = {{.00211f, .00337f, .00461f}, {.00223f, .00317f, .00479f}};
        static const float df[2][4] = {{.0071f, .0113f, .0179f, .0271f}, {.0077f, .0107f, .0187f, .0259f}};
        for (int c = 0; c < 2; c++)
        {
            Line& l = line[c];
            l.buf.assign(n, 0.f);
            l.smearLen = l.diffLen = 0;
            for (int k = 0; k < 3; k++) { l.smear[k].size(int(sm[c][k] * sr)); l.smearLen += l.smear[k].n; }
            for (int k = 0; k < 4; k++) { l.diff[k].size(int(df[c][k] * sr)); l.diffLen += l.diff[k].n; }
        }
        warm = false;
        reset();
    }

    // Empty the disc. A preset pick calls this in the middle of the sound, so the echo that is cut off sinks to 0 in a few ms
    // and the dry level glides to its new place.
    void reset()
    {
        for (int c = 0; c < 2; c++)                       // it goes on in the direction it had, then sinks: no corner
        {
            const bool ok = warm && std::fabs(wetOut[c]) < 4 && std::fabs(wetWas[c]) < 4;
            slope[c] = ok ? wetOut[c] - wetWas[c] : 0; sink[c] = ok ? wetOut[c] + slope[c] : 0;
            wetOut[c] = wetWas[c] = 0;
        }
        rec = warm ? 0.f : 1.f;
        sinking = sink[0] != 0 || sink[1] != 0 || slope[0] != 0 || slope[1] != 0;
        for (Line& l : line)
        {
            l.buf.clear(1);                           // the first write goes to 1
            for (auto& a : l.smear) a.clear();
            for (auto& a : l.diff) a.clear();
            l.clearFilters();
        }
        w = 0; pos = 0; ph = 0; belt = beltAim = 0; rng = 0x6d2b79f5u; fresh = true; gov = 1; pin = pinHold = pwet = 0; fade = 1; snapping = false;
        envIn = 0; slipNow = slipAim = 0; slipWait = 0; leakNow = 1; leakAim = 1; leakWait = 0; grainPh = 0; kin[0] = kin[1] = kout[0] = kout[1] = 0;
    }

    // Jump to the new times behind a short fade instead of winding the motor up or down (a program was picked).
    void snap() { snapping = true; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (Line& l : line) l.buf.tend(n);
        for (int at = 0; at < n;)
        {
            if (pos == 0) control(s);
            const int m = std::min(n - at, kChunk - pos);
            audio(s, inL + at, inR + at, outL + at, outR + at, m);
            at += m; pos = (pos + m) % kChunk;
        }
    }

    float governor() const { return gov; }

private:
    struct Line
    {
        gc::Twin<float> buf;                          // two copies: emptied at once by a preset pick, cleaned bit by bit
        AllPass smear[3], diff[4];
        int smearLen = 0, diffLen = 0;
        float T = 0, d = 0, dStep = 0;                // seconds x sr: motor position; the head's delay and its step per sample
        float hpz = 0, ex = 0, ey = 0, dx = 0, dy = 0, u1 = 0, lp1 = 0, lp2 = 0, b1 = 0, b2 = 0, ghost = 0, y = 0;
        void clearFilters() { hpz = ex = ey = dx = dy = u1 = lp1 = lp2 = b1 = b2 = ghost = y = 0; }
    } line[2];

    // a value that ramps in a straight line over one chunk
    struct Ramp
    {
        float v = 0, step = 0;
        void to(float t, float k, bool jump) { if (jump) { v = t; step = 0; return; }
            float goal = v + (t - v) * k; if (std::fabs(t - goal) < 1e-6f) goal = t; step = (goal - v) / kChunk; end = goal; }
        void land() { if (step != 0) { v = end; step = 0; } }
        float tick() { const float o = v; v += step; return o; }
        float end = 0;
    };
    Ramp gDry, gWet, gFb, gHold, gIn[2], fbM[4], outM[4], gSer, gSmear, gDiff, gDiffMix, gG, gBias, gGrain, gGhost, gSwap, gAm, gMake, gGov, gFade;
    Ramp* all[25] = {&gDry, &gWet, &gFb, &gHold, &gIn[0], &gIn[1], &fbM[0], &fbM[1], &fbM[2], &fbM[3], &outM[0], &outM[1], &outM[2], &outM[3], &gSer, &gSmear,
                     &gDiff, &gDiffMix, &gGrain, &gGhost, &gSwap, &gAm, &gMake, &gGov, &gFade};

    float sr = 44100;
    size_t mask = 0, w = 0;
    int pos = 0;
    uint32_t rng = 1;
    bool warm = false, sinking = false;            // has made sound since prepare(); a cut-off echo is still sinking
    float rec = 1, wetOut[2]{}, wetWas[2]{}, sink[2]{}, slope[2]{};
    bool fresh = true, snapping = false, wasOrgan = false;
    float ph = 0, belt = 0, beltAim = 0;
    float tone = .5f, grit = .3f, topScale = 1, lowHz = 35, bodyHz = 1000, bodyGain = .2f;       // smoothed at control rate
    float aLp = .3f, aHp = .01f, g = 1, bias = 0, invSlope = 1, biasOut = 0, aEmph = .1f, bodyF = .1f, bodyQ = 1.4f;
    float gov = 1, pin = 0, pinHold = 0, pwet = 0, kin[2]{}, kout[2]{}, fade = 1, envIn = 0;
    float slipNow = 0, slipAim = 0, leakNow = 1, leakAim = 1, grainPh = 0, sparkP = 0;
    int slipWait = 0, leakWait = 0, flush = 0;

    // Dry + repeats, kept under full scale. The dry sound itself is never touched, however loud it comes in.
    static float join(float dry, float wet) { return ceiling(dry + wet, std::max(.88f, std::fabs(dry)), .07f); }

    float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(int32_t(rng)) * 4.6566129e-10f; }
    float frand() { return .5f + .5f * noise(); }

    // cubic Hermite between the four samples round the head
    float read(const Line& l, float d) const
    {
        const int i = int(d);
        const float f = d - float(i);
        const float* b = &l.buf[0];
        const float y0 = b[(w - size_t(i) + 1) & mask], y1 = b[(w - size_t(i)) & mask], y2 = b[(w - size_t(i) - 1) & mask], y3 = b[(w - size_t(i) - 2) & mask];
        const float c1 = .5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - .5f * y3, c3 = .5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    // One turn of the disc: out of round (1), oval (2), a dent (3). Always the same disc, so the ear learns it.
    static float profile(float p, float rough)
    {
        return (sine(p) + rough * (.38f * sine(2 * p + .18f) + .20f * sine(3 * p + .41f))) / (1 + .34f * rough);
    }

    void control(const Settings& s)
    {
        for (Ramp* r : all) r->land();
        const VoiceSpec& v = spec(s.voice);
        const bool j = fresh;
        const float dt = kChunk / sr, k = 1 - std::exp(-dt / .012f), slow = 1 - std::exp(-dt / .030f);
        auto glide = [&](float& x, float t) { x = j ? t : x + (t - x) * slow; };

        // ---- times: the motor cannot jump, so a new time is a glide you hear as a bend --------------------------------
        float want[2] = {s.timeL, s.timeR};
        if (s.voice == Organ) want[0] = want[1] = kOrganTime;
        if (!j && (s.voice == Organ) != wasOrgan) snapping = true;                  // to or from the fixed 211 ms: no long glide
        wasOrgan = s.voice == Organ;
        const bool jump = j || (snapping && fade == 0);                              // one chunk after the fade is down: the level has landed on 0
        if (jump) { snapping = false; flush = (line[1].smearLen + (gDiffMix.v > 0 ? line[1].diffLen : 0)) / kChunk + 1; }     // stay down until the seam has left the smear
        else if (flush > 0) --flush;
        if (snapping) fade = std::max(0.f, fade - dt / .008f);
        else if (flush == 0) fade = std::min(1.f, fade + dt / .012f);
        if (j) { fade = 1; flush = 0; }

        // the wobble: the disc's shape at Rate, and a belt that slips slowly by itself
        ph += s.rate * dt; ph -= std::floor(ph);
        if (frand() < dt * 1.7f) beltAim = noise();
        belt += (beltAim - belt) * (1 - std::exp(-dt / .45f));
        const float rough = .25f + .9f * s.oil;
        const float amt = s.depth * std::sqrt(s.depth) * .0115f * v.wobble / (1 + s.rate / .8f) * sr;
        const float off = s.voice == Organ ? .5f : .27f;
        const float prof[2] = {profile(ph, rough), profile(ph + off, rough)};

        // bends that move the motor
        if (s.slip > 0)
        {
            if (--slipWait <= 0) { const bool up = slipAim == 0; slipAim = up ? (.25f + .75f * frand()) * s.slip * .07f * sr : 0; slipWait = int((up ? .06f + .12f * frand() : .25f + 1.6f * frand()) / dt); }
        }
        else slipAim = 0;
        slipNow += (slipAim - slipNow) * (1 - std::exp(-dt / (slipAim > slipNow ? .05f : .14f)));
        const float drag = s.drag * .028f * sr * std::min(1.f, envIn * 2.2f);

        for (int c = 0; c < 2; c++)
        {
            Line& l = line[c];
            const float goal = clampf(want[c], .012f, kMaxTime) * sr;
            if (jump) l.T = goal;
            else { const float lim = .62f * kChunk; l.T += clampf((goal - l.T) * (1 - std::exp(-dt / .11f)), -lim, lim); }
            const float room = std::max(0.f, l.T - float(l.smearLen) - 24) * .8f;                       // the head can never pass the writer
            const float wob = clampf(amt * (prof[c] + .5f * s.oil * belt), -room, room);
            const float d = std::max(l.T + wob + slipNow + drag - float(l.smearLen), 4.f);
            if (jump) l.d = d;
            l.dStep = (d - l.d) / kChunk;
        }

        // ---- tone and grit ---------------------------------------------------------------------------------------------
        glide(tone, s.tone); glide(grit, s.grit); glide(topScale, v.top); glide(lowHz, v.low); glide(bodyHz, v.bodyHz); glide(bodyGain, v.bodyGain);
        const float fc = 650 * std::pow(15.4f, tone) * topScale * (1 - .22f * s.oil) * (s.leak > 0 ? 1 - .5f * s.leak * (1 - leakNow) : 1);
        aLp = 1 - std::exp(-6.2831853f * std::min(fc * 1.55f, sr * .45f) / sr);
        const float up = std::max(0.f, tone * 2 - 1);
        aHp = 1 - std::exp(-6.2831853f * (lowHz + 420 * up * up) / sr);
        const float drv = .55f * std::pow(26.f, grit) * v.drive;
        g = j ? drv : g + (drv - g) * slow;
        bias = .10f + .34f * grit;
        const float q = 1 / std::sqrt(1 + bias * bias);
        biasOut = (bias + bias) / (std::sqrt(1 + bias * bias) + std::sqrt(1 + bias * bias));      // written like the clipper itself: silence stays exactly 0
        if (j) for (Line& l : line) l.u1 = bias;
        invSlope = 1 / (g * q * q * q);
        aEmph = 1 - std::exp(-6.2831853f * 1400 / sr);
        bodyF = 2 * std::sin(3.14159265f * std::min(bodyHz, sr * .16f) / sr);

        // ---- routing ---------------------------------------------------------------------------------------------------
        float in[2] = {1, 1}, fb[4] = {0, 1, 1, 0}, out[4] = {1, 0, 0, 1}, ser = 0, wash = clampf(s.space * 2 - 1, 0, 1);    // fb: L<-L, L<-R, R<-L, R<-R
        if (s.route == Mono)
        {
            out[0] = out[2] = 1; out[1] = out[3] = 0;
            fb[0] = 1; fb[1] = 0; fb[2] = 0; fb[3] = 1;
            if (s.space >= 1 / 6.f) { out[0] = out[1] = out[2] = out[3] = .74f; }
            if (s.space >= 2 / 6.f) { fb[0] = 0; fb[1] = 1; fb[3] = 0; in[1] = 0; ser = 1; }          // L runs into R, R feeds L
        }
        else
        {
            const float a = .5f * (1 - std::min(1.f, s.space * 2)), nrm = 1 / std::sqrt((1 - a) * (1 - a) + a * a);
            out[0] = out[3] = (1 - a) * nrm; out[1] = out[2] = a * nrm;
        }
        const float on = s.on ? 1.f : 0.f;
        gIn[0].to(in[0] * on, k, j); gIn[1].to(in[1] * on, k, j);
        for (int i = 0; i < 4; i++) { fbM[i].to(fb[i], k, j); outM[i].to(out[i], k, j); }
        gSer.to(ser, k, j);

        // ---- feedback: up to 97 % ordinary repeats, the last twentieth of the knob crosses over to the endless loop ------
        float hold = s.hold ? 1.f : smooth((s.feedback - .95f) / .05f), amount = std::min(s.feedback / .95f, 1.f) * .97f;
        if (!s.on) { hold = 0; amount = std::min(amount, .88f); }                                        // switched off, a loop must end
        const float ghost = (.055f * s.oil + .55f * s.flood) * (1 - hold);
        gFb.to(amount * (1 - .75f * ghost), k, j); gHold.to(hold, k, j); gGhost.to(ghost, k, j);

        gSmear.to(.62f * v.smear * (.35f + .65f * s.oil), k, j);
        gDiffMix.to(smooth(wash * 12), k, j);
        gDiff.to(.74f * std::sqrt(wash), k, j);
        gGrain.to(v.grain * (.5f + .9f * s.grit) + .06f * s.oil * s.grit, k, j);
        gSwap.to(s.swap, k, j);
        gAm.to(1 - .26f * s.depth * (.4f + .6f * s.oil) * (.5f + .5f * prof[0]), k, j);
        const float ref = .22f * g;
        gMake.to(std::pow(1 + ref * ref, .36f) * v.trim, k, j);

        // ---- bends on level --------------------------------------------------------------------------------------------
        if (s.leak > 0)
        {
            if (--leakWait <= 0) { leakAim = frand() < .2f + .55f * s.leak ? 1 - s.leak * (.5f + .5f * frand()) : 1; leakWait = int((.03f + .22f * frand()) / dt); }
        }
        else leakAim = 1;
        leakNow += (leakAim - leakNow) * (1 - std::exp(-dt / .018f));
        sparkP = s.spark * s.spark * 900 / sr;

        // ---- the governor: the repeats may never be louder than what you play --------------------------------------------
        // It only turns down while there is something to compare with; a tail is left alone.
        if (pin > 1e-8f && pin > .08f * pinHold)
        {
            const float t = std::min(1.f, std::sqrt(pinHold / std::max(pwet, 1e-9f)));
            gov += (t - gov) * (1 - std::exp(-dt / (t < gov ? .05f : .5f)));
        }
        pinHold = std::max(pin, pinHold * std::exp(-dt / 4.f));
        gGov.to(gov * leakNow, .5f, j);

        // ---- levels: dry and wet together never add up to more than unity -------------------------------------------------
        const float n = 1 / std::sqrt(std::max(1.f, s.dry * s.dry + s.wet * s.wet));
        gDry.to(s.on ? s.level * s.dry * n : 1.f, k, j && !warm);
        warm = true;
        gFade.to(fade, 1, j);                                                       // the loop fades with it, or the jump would be written on the disc
        gWet.to(s.level * s.wet * n * fade, fade < 1 ? 1.f : k, j);
        fresh = false;
    }

    void audio(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const bool mono = s.route != Stereo;
        const float sinkA = 1 / (.003f * sr), recK = 1 / (.010f * sr);
        const float kEmph = .9f, p = 1 - aEmph, e0 = 1 + kEmph - kEmph * aEmph, e1 = (1 + kEmph) * p, ie0 = 1 / e0;    // emphasis shelf and its exact inverse
        const float aEnv = 60 / sr, aPow = 5 / sr, aK = 1 - std::exp(-6.2831853f * 1500 / sr);
        const bool holding = gHold.v > 0 || gHold.step != 0, ghosts = gGhost.v > 0 || gGhost.step != 0,
                   swapping = gSwap.v > 0 || gSwap.step != 0;
        const float gearRate = s.gear == Back ? -1.f : s.gear == Half ? .5f : 2.f;

        for (int i = 0; i < n; i++)
        {
            const float x[2] = {std::isfinite(inL[i]) ? clampf(inL[i], -8, 8) : 0, std::isfinite(inR[i]) ? clampf(inR[i], -8, 8) : 0};
            const float mid = .5f * (x[0] + x[1]);
            const float level = std::max(std::fabs(x[0]), std::fabs(x[1]));
            envIn += (level - envIn) * (level > envIn ? 6 * aEnv : aEnv * .3f);

            const float smear = gSmear.tick(), diffMix = gDiffMix.tick(), dg = gDiff.tick(), grain = gGrain.tick(), swap = gSwap.tick();
            const float hold = gHold.tick(), fb = gFb.tick(), ghost = gGhost.tick(), am = gAm.tick();
            float y[2], still[2] = {0, 0};

            for (int c = 0; c < 2; c++)
            {
                Line& l = line[c];
                float r = read(l, l.d);
                if (swapping)                                                      // the disc runs backwards, or in another gear: two heads take turns
                {
                    const float G = clampf(l.T, .05f * sr, .4f * sr), slope = 1 - gearRate;
                    float mixd = 0;
                    for (int h = 0; h < 2; h++)
                    {
                        float q = grainPh + .5f * h; q -= std::floor(q);
                        const float win = .5f + .5f * sine(q - .25f);
                        const float at = slope >= 0 ? l.T + slope * q * G : l.T + (1 - q) * G;
                        mixd += win * read(l, std::max(at - float(l.smearLen), 4.f));
                    }
                    r = lerp(r, mixd, swap);
                    if (c == 0) { grainPh += 1 / G; if (grainPh >= 1) grainPh -= 1; }
                }
                // The washed head starts early by the diffuser's own length, so there is no step at noon. It always runs: a diffuser that
                // was left standing would play old sound when Space comes back.
                float q = read(l, std::max(l.d - float(l.diffLen), 4.f));
                for (auto& a : l.diff) q = a.run(q, dg);
                r = lerp(r, q, diffMix);
                l.d += l.dStep;
                for (auto& a : l.smear) r = a.run(r, smear);

                if (grain > 0) r *= 1 + grain * noise();                          // the grain of the coating: only there while sound is
                l.hpz += (r - l.hpz) * aHp; r -= l.hpz;
                // emphasis -> soft clip (first-order anti-aliased, written so that nothing cancels) -> the opposite emphasis
                const float em = e0 * r - e1 * l.ex + p * l.ey; l.ex = r; l.ey = em;
                const float u = em * g + bias;
                float sat = (u + l.u1) / (std::sqrt(1 + u * u) + std::sqrt(1 + l.u1 * l.u1)) - biasOut;
                l.u1 = u; sat *= invSlope;
                const float de = (sat - p * l.dx + e1 * l.dy) * ie0; l.dx = sat; l.dy = de;
                l.lp1 += (de - l.lp1) * aLp; l.lp2 += (l.lp1 - l.lp2) * aLp;
                y[c] = l.lp2;
                if (holding) still[c] = l.buf[(w - size_t(std::max(1.f, l.T + .5f))) & mask];
            }

            // ---- back on to the disc ----
            const float fd = gFade.tick(), back[2] = {fd * lerp(fb * y[0], still[0], hold), fd * lerp(fb * y[1], still[1], hold)};
            const float m0 = fbM[0].tick(), m1 = fbM[1].tick(), m2 = fbM[2].tick(), m3 = fbM[3].tick(), ser = gSer.tick();
            float put[2] = {gIn[0].tick() * (mono ? mid : x[0]) + m0 * back[0] + m1 * back[1],
                            gIn[1].tick() * (mono ? mid : x[1]) + m2 * (1 - ser) * back[0] + m3 * back[1] + ser * fd * lerp(y[0], still[0], hold)};
            if (sparkP > 0 && frand() < sparkP) { const float z = noise() * envIn * 2.2f; put[rng & 1] += z; }
            const float pen = rec < 1 ? smooth(rec) : 1.f;                               // after a pick the brush touches down softly
            rec = std::min(1.f, rec + recK);
            for (int c = 0; c < 2; c++)
            {
                Line& l = line[c];
                if (ghosts)                                                         // charge the wiper left behind, one turn later
                {
                    const float r = l.buf[(w - size_t(l.T * 1.31f)) & mask];
                    l.ghost += (r - l.ghost) * .12f;
                    put[c] += ghost * l.ghost;
                }
                l.buf[(w + 1) & mask] = ceiling(put[c] * pen, 1.1f, .5f);
            }
            w = (w + 1) & mask;

            // ---- out ----
            const float make = gMake.tick() * am;
            float z[2];
            for (int c = 0; c < 2; c++)                                             // the resonance of the wiper and its little amplifier
            {
                Line& l = line[c];
                l.b1 += bodyF * l.b2;
                const float hp = y[c] - l.b1 - bodyQ * l.b2;
                l.b2 += bodyF * hp;
                z[c] = (y[c] + bodyGain * bodyQ * l.b2) * make;
            }
            const float o0 = outM[0].tick(), o1 = outM[1].tick(), o2 = outM[2].tick(), o3 = outM[3].tick();
            const float a = o0 * z[0] + o1 * z[1], b = o2 * z[0] + o3 * z[1];

            // loudness of both, with the treble weighted up the way the ear does
            kin[0] += (x[0] - kin[0]) * aK; kin[1] += (x[1] - kin[1]) * aK; kout[0] += (a - kout[0]) * aK; kout[1] += (b - kout[1]) * aK;
            const float i0 = 1.6f * x[0] - .6f * kin[0], i1 = 1.6f * x[1] - .6f * kin[1], w0 = 1.6f * a - .6f * kout[0], w1 = 1.6f * b - .6f * kout[1];
            pin += (i0 * i0 + i1 * i1 - pin) * aPow; pwet += (w0 * w0 + w1 * w1 - pwet) * aPow;

            const float gw = gWet.tick() * gGov.tick(), gd = gDry.tick();
            wetWas[0] = wetOut[0]; wetWas[1] = wetOut[1];
            wetOut[0] = ceiling(a * gw, .7f, .25f); wetOut[1] = ceiling(b * gw, .7f, .25f);
            if (sinking)
            {
                for (int c = 0; c < 2; c++) { wetOut[c] += sink[c]; slope[c] -= sinkA * (2 * slope[c] + sinkA * sink[c]); sink[c] += slope[c]; }
                if (std::fabs(sink[0]) + std::fabs(sink[1]) + (std::fabs(slope[0]) + std::fabs(slope[1])) * 100 < 1e-5f) { sink[0] = sink[1] = slope[0] = slope[1] = 0; sinking = false; }
            }
            outL[i] = join(x[0] * gd, wetOut[0]);
            outR[i] = join(x[1] * gd, wetOut[1]);
        }
    }
};
}  // namespace gz
