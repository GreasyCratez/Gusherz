// Gusherz - a stereo oil can delay: warm, wobbling, a little dirty. A stereo voice and three mono voices
// (Modern, Organ, Vintage). The sound is made in gz_engine.h; this file is the front panel:
// parameters, programs, the clock and the Tap switch.
//
// input -> [disc L, disc R: wobble, smear, grit, tone, feedback between them] -> width -> governor -> Wet + Dry -> Level
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "gz_engine.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pLevel, pDry, pWet, pRate, pDepth, pTone, pGrit, pTimeL, pFeedback, pTimeR, pSpace, pTap, pOn, pVoice, pRoute, pSync, pOil,
         bSlip, bDrag, bLeak, bSpark, bFlood, bSwap, bGear, bBend, pTouchX, pTouch, kCount };
enum Sync { Free, TapTempo, Clock };

constexpr float kShort = 30, kLong = 1000;                        // ms: the range of the Time knobs in Free
const float kNote[6] = {.25f, .375f, .5f, 2 / 3.f, .75f, 1};      // of a quarter note, in the order printed round the Time knobs
const char* const kNoteName[6] = {"1/16", "1/16.", "1/8", "1/4T", "1/8.", "1/4"};
int zone(float ms) { return std::max(0, std::min(5, int(6 * std::log(ms / kShort) / std::log(kLong / kShort)))); }
float zoneMs(int z) { return kShort * std::pow(kLong / kShort, (z + .5f) / 6); }
}

class Gusherz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Gusherz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('G', 's', 'h', 'z');
        i.version = 1020; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 4;
        return i;
    }

    gz::Engine engine;
    float sr = 44100;
    float last[kCount]{};
    bool first = true;
    // the clock. Atomics: the screen asks for value texts from another thread.
    std::atomic<float> quarter{.5f};                              // seconds: what was tapped
    std::atomic<bool> tapped{false};                              // Sync is Free, but a tempo was tapped in: the Time knobs pick notes until one of them is turned... or Sync is
    std::atomic<bool> clocked{false};                             // the MPC told us its tempo
    std::atomic<bool> touchWas{false};
    std::atomic<bool> tapWas{false};                              // the Tap parameter as it was last written
    std::atomic<int> presses{0};                                  // Tap went down: counted as it is written, a quick tap can be over before the next block
    bool held = false;                                            // pressed by a finger, not by a loaded project
    int64_t now = 0, tapAt = -1, downAt = 0;
    float taps[4]{};
    int numTaps = 0;

    bool noted() const { const int s = getInt(pSync); return s == TapTempo || (s == Clock && clocked.load(std::memory_order_relaxed)) || (s == Free && tapped.load(std::memory_order_relaxed)); }

    void tap()
    {
        const float gap = tapAt < 0 ? 99.f : float(now - tapAt) / sr;
        tapAt = now;
        if (gap < .15f) return;                                    // a bounce
        if (gap > 2.0f) { numTaps = 0; return; }                   // the first of a new count
        if (numTaps > 0 && std::fabs(gap - taps[(numTaps - 1) & 3]) > .3f * gap) numTaps = 0;
        taps[numTaps++ & 3] = gap;
        const int n = std::min(numTaps, 4);
        float sum = 0;
        for (int i = 0; i < n; i++) sum += taps[i];
        quarter.store(sum / n, std::memory_order_relaxed);
        if (getInt(pSync) == Free) tapped.store(true, std::memory_order_relaxed);
        if (getInt(pSync) == Clock) { set(pSync, TapTempo); notifyHostParameterChanged(pSync); }   // tapping takes over from the MPC's tempo; one report per change
    }

public:
    Gusherz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("level", "Level", -24, 12, 0, "", 1));             // the whole pedal; harmless when the host nudges it
        addParam(mpc::intParam("dry", "Dry", 0, 100, 100, ""));
        addParam(mpc::intParam("wet", "Wet", 0, 100, 62, ""));
        addParam(mpc::logParam("rate", "Rate", .1f, 12, .8f, "", 2));               // turns of the disc
        addParam(mpc::intParam("depth", "Depth", 0, 100, 34, ""));                   // 0 = no wobble at all
        addParam(mpc::intParam("tone", "Tone", 0, 100, 54, ""));                     // low-pass; past noon a high-pass joins in
        addParam(mpc::intParam("grit", "Grit", 0, 100, 32, ""));
        addParam(mpc::logParam("time_l", "Time L", kShort, kLong, zoneMs(4), "", 0));
        addParam(mpc::intParam("feedback", "Feedback", 0, 100, 38, ""));             // 95..100 crosses over to an endless loop
        addParam(mpc::logParam("time_r", "Time R", kShort, kLong, zoneMs(2), "", 0));
        addParam(mpc::intParam("space", "Space", 0, 100, 50, ""));
        addParam(mpc::boolParam("tap", "Tap", false));                                 // tap = tempo, hold = endless (the Q-Link and automation; the finger has Touch)
        addParam(mpc::boolParam("on", "On", true));                                    // off lets the repeats ring out
        addParam(mpc::choiceParam("voice", "Voice", {"Gusher", "Modern", "Organ", "Vintage"}, 0));
        addParam(mpc::choiceParam("route", "Route", {"Mono", "Miso", "Stereo"}, 2));
        addParam(mpc::choiceParam("sync", "Sync", {"Free", "Tap", "MPC"}, 2));
        addParam(mpc::intParam("oil", "Oil", 0, 100, 40, ""));                        // ours: smear, ghosts, a rougher disc
        addParam(mpc::intParam("b_slip", "Slip", 0, 100, 0, ""));
        addParam(mpc::intParam("b_drag", "Drag", 0, 100, 0, ""));
        addParam(mpc::intParam("b_leak", "Leak", 0, 100, 0, ""));
        addParam(mpc::intParam("b_spark", "Spark", 0, 100, 0, ""));
        addParam(mpc::intParam("b_flood", "Flood", 0, 100, 0, ""));
        addParam(mpc::intParam("b_swap", "Swap", 0, 100, 0, ""));
        addParam(mpc::choiceParam("b_gear", "Gear", {"Back", "Half", "Double"}, 0));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        addParam(mpc::floatParam("touch_x", "Touch X", 0, 1, 0, ""));                  // the TAP / HOLD key is a touch pad, and a pad has two directions; nothing reads this one
        addParam(mpc::floatParam("touch", "Touch", 0, 1, 0, ""));                      // where the finger is on the key: anything above 0 is down
        programs();
    }

    void prepare(double rate, int) override
    {
        sr = float(rate > 0 ? rate : 44100);
        engine.prepare(sr);
        first = true; now = 0; tapAt = -1; held = false; numTaps = 0;
    }
    void reset() override { engine.reset(); first = true; held = false; tapAt = -1; numTaps = 0; }

    void parameterChanged(int i, float v) override
    {
        if (i == pTap && !tapWas.exchange(v > .5f, std::memory_order_relaxed) && v > .5f) presses.fetch_add(1, std::memory_order_relaxed);
        if (i == pTouch && !touchWas.exchange(v > 0, std::memory_order_relaxed) && v > 0) presses.fetch_add(1, std::memory_order_relaxed);
    }

    // A tapped tempo is saved with the project.
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        const float q = quarter.load();
        out.assign(6, 0); out[0] = 1; out[1] = tapped.load() ? 1 : 0;
        std::memcpy(out.data() + 2, &q, 4);
    }
    void loadExtraState(const uint8_t* d, size_t n) override
    {
        if (n < 6 || d[0] != 1) return;
        float q; std::memcpy(&q, d + 2, 4);
        if (q >= .1f && q <= 2.5f) { quarter.store(q); tapped.store(d[1] != 0); first = true; }
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        if (i == pTimeL || i == pTimeR)
        {
            if (getInt(pVoice) == gz::Organ) { out = "211 ms"; return true; }
            if (!noted()) { std::snprintf(s, sizeof s, "%d ms", int(v + .5f)); out = s; return true; }
            out = kNoteName[zone(v)]; return true;
        }
        if (i == pSpace)
        {
            const float x = v * .01f;
            if (x > .505f) std::snprintf(s, sizeof s, "Wash %d", int((x * 2 - 1) * 100 + .5f));
            else if (getInt(pRoute) == gz::Mono) std::snprintf(s, sizeof s, "%s", x < 1 / 6.f ? "Single" : x < 2 / 6.f ? "Parallel" : "Series");
            else std::snprintf(s, sizeof s, "Wide %d", int(x * 200 + .5f));
            out = s; return true;
        }
        if (i == pFeedback && v >= 99.5f) { out = "Endless"; return true; }
        // the unit is part of the text: the MPC shows only the text, desktop hosts add the (empty) label
        if (i == pLevel) std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v));
        else if (i == pRate) std::snprintf(s, sizeof s, v < 10 ? "%.2f Hz" : "%.1f Hz", double(v));
        else if (i == pTouchX || i == pTouch) std::snprintf(s, sizeof s, "%.2f", double(v));      // a number: two words would make it a two-step switch
        else if (i == pTap || i == pOn || (i >= pVoice && i <= pSync) || i == bGear || i == bBend) return false;
        else std::snprintf(s, sizeof s, "%d %%", int(v + .5f));
        out = s; return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        // ---- the Tap switch: down-strokes make the tempo, a long press holds the sound ----
        const bool down = getBool(pTap) || get(pTouch) > 0;
        const bool long_ = held && float(now - downAt) > .35f * sr;
        if (presses.exchange(0, std::memory_order_relaxed) > 0 && !first) { downAt = now; held = true; tap(); }
        const bool holding = held && float(now - downAt) > .35f * sr && down;
        if (!down) { if (long_) { tapAt = -1; numTaps = 0; } held = false; }      // a long press is not part of a tempo

        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);

        // ---- what moved since the last block ----
        int moved = 0;
        if (!first)
        {
            for (int i = 0; i < kCount; i++) moved += i != pTap && i != pTouchX && i != pTouch && t[i] != last[i];
            if (tapped.load(std::memory_order_relaxed) && (t[pSync] != last[pSync] || (moved < 4 && (t[pTimeL] != last[pTimeL] || t[pTimeR] != last[pTimeR])))) tapped.store(false, std::memory_order_relaxed);
            if (moved >= 4) engine.snap();                          // a program, not a hand: no motor glide
        }
        std::copy(t, t + kCount, last);

        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        clocked.store(tempo, std::memory_order_relaxed);

        gz::Settings s;
        s.level = std::pow(10.f, t[pLevel] * .05f);
        s.dry = std::pow(t[pDry] * .01f, 1.5f); s.wet = std::pow(t[pWet] * .01f, 1.5f);
        s.rate = t[pRate]; s.depth = t[pDepth] * .01f; s.tone = t[pTone] * .01f; s.grit = t[pGrit] * .01f; s.feedback = t[pFeedback] * .01f;
        s.space = t[pSpace] * .01f; s.oil = t[pOil] * .01f; s.voice = int(t[pVoice] + .5f); s.route = int(t[pRoute] + .5f);
        s.on = t[pOn] > .5f; s.hold = holding;
        const float q = int(t[pSync] + .5f) == Clock && tempo ? float(60 / ctx.transport.bpm) : quarter.load(std::memory_order_relaxed);
        const bool notes = noted();
        s.timeL = notes ? q * kNote[zone(t[pTimeL])] : t[pTimeL] * .001f;
        s.timeR = notes ? q * kNote[zone(t[pTimeR])] : t[pTimeR] * .001f;
        while (s.timeL > gz::Engine::kMaxTime) s.timeL *= .5f;     // too long for the disc: half of it still fits the beat
        while (s.timeR > gz::Engine::kMaxTime) s.timeR *= .5f;
        if (t[bBend] > .5f)
        {
            s.slip = t[bSlip] * .01f; s.drag = t[bDrag] * .01f; s.leak = t[bLeak] * .01f; s.spark = t[bSpark] * .01f; s.flood = t[bFlood] * .01f;
            s.swap = t[bSwap] * .01f; s.gear = int(t[bGear] + .5f);
        }

        // In-place buffers are fine: every frame is read before it is written. Missing channels get a scratch block.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
        now += n;
        first = false;
    }

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v = {0, 100, 62, .8f, 34, 54, 32, zoneMs(4), 38, zoneMs(2), 50, 0, 1, 0, 2, Clock, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    void programs()
    {
        using namespace gz;
        const float s16 = zoneMs(0), d16 = zoneMs(1), e8 = zoneMs(2), t4 = zoneMs(3), d8 = zoneMs(4), q4 = zoneMs(5);
        const float sF = Free;
        prog("Init", {});
        // rhythm
        prog("First Strike", {{pDepth, 28}, {pTone, 62}, {pGrit, 40}, {pTimeL, e8}, {pTimeR, d8}, {pFeedback, 46}, {pOil, 50}});
        prog("Derrick Row", {{pTimeL, d8}, {pTimeR, d8}, {pFeedback, 52}, {pTone, 48}, {pDepth, 22}, {pWet, 58}});
        prog("Pump Jack", {{pTimeL, q4}, {pTimeR, e8}, {pFeedback, 44}, {pGrit, 58}, {pTone, 44}, {pRate, .5f}, {pDepth, 40}, {pOil, 55}});
        prog("Boom Bap Crude", {{pTimeL, d16}, {pTimeR, e8}, {pFeedback, 28}, {pGrit, 62}, {pTone, 38}, {pWet, 52}, {pVoice, Vintage}, {pDepth, 24}});
        prog("Three Shifts", {{pTimeL, t4}, {pTimeR, e8}, {pFeedback, 55}, {pTone, 60}, {pSpace, 56}});
        prog("Sixteen Tons", {{pTimeL, s16}, {pTimeR, d16}, {pFeedback, 58}, {pTone, 66}, {pGrit, 24}, {pWet, 50}, {pDepth, 18}});
        prog("Dub Wellhead", {{pTimeL, d8}, {pTimeR, q4}, {pFeedback, 78}, {pTone, 72}, {pGrit, 52}, {pDepth, 26}, {pWet, 56}, {pOil, 45}});
        // short
        prog("Slap Town", {{pSync, sF}, {pTimeL, 118}, {pTimeR, 131}, {pFeedback, 8}, {pGrit, 38}, {pTone, 58}, {pDepth, 20}, {pWet, 66}, {pVoice, Modern}});
        prog("Vocal Slick", {{pSync, sF}, {pTimeL, 96}, {pTimeR, 142}, {pFeedback, 14}, {pTone, 50}, {pGrit, 22}, {pSpace, 62}, {pWet, 48}, {pDepth, 26}});
        prog("Two Singers", {{pSync, sF}, {pTimeL, 34}, {pTimeR, 43}, {pFeedback, 0}, {pTone, 72}, {pGrit, 12}, {pDepth, 48}, {pRate, .6f}, {pWet, 74}});
        prog("Chorus Rig", {{pSync, sF}, {pTimeL, 30}, {pTimeR, 37}, {pFeedback, 12}, {pTone, 66}, {pGrit, 18}, {pDepth, 72}, {pRate, .75f}, {pWet, 80}});
        prog("Seasick Barge", {{pSync, sF}, {pDry, 0}, {pWet, 100}, {pTimeL, 32}, {pTimeR, 32}, {pFeedback, 0}, {pTone, 62}, {pDepth, 78}, {pRate, 3.6f}});
        prog("Snare Drum Shed", {{pSync, sF}, {pTimeL, 52}, {pTimeR, 71}, {pFeedback, 48}, {pTone, 46}, {pGrit, 48}, {pSpace, 78}, {pWet, 54}, {pDepth, 20}, {pOil, 65}});
        // the first pedal: one line in the middle
        prog("Old Modern", {{pSync, sF}, {pVoice, Modern}, {pRoute, Mono}, {pSpace, 0}, {pTimeL, 390}, {pFeedback, 42}, {pDepth, 40}, {pTone, 56}, {pWet, 64}});
        prog("Old Organ", {{pSync, sF}, {pVoice, Organ}, {pRoute, Mono}, {pSpace, 0}, {pFeedback, 58}, {pDepth, 62}, {pRate, 1.6f}, {pWet, 72}, {pGrit, 24}});
        prog("Old Vintage", {{pSync, sF}, {pVoice, Vintage}, {pRoute, Mono}, {pSpace, 0}, {pTimeL, 310}, {pFeedback, 46}, {pDepth, 38}, {pGrit, 55}, {pWet, 60}});
        prog("Organ Loft", {{pVoice, Organ}, {pFeedback, 66}, {pDepth, 56}, {pRate, 2.4f}, {pSpace, 68}, {pWet, 74}, {pTone, 60}, {pGrit, 20}});
        prog("Slow Rotor Oil", {{pVoice, Organ}, {pDry, 40}, {pWet, 90}, {pFeedback, 22}, {pDepth, 82}, {pRate, .7f}, {pTone, 64}, {pOil, 60}});
        // wide and washed
        prog("Black Rain", {{pTimeL, d8}, {pTimeR, q4}, {pFeedback, 68}, {pSpace, 100}, {pTone, 40}, {pDepth, 46}, {pRate, .45f}, {pOil, 70}, {pWet, 72}});
        prog("Golden Hour", {{pTimeL, q4}, {pTimeR, d8}, {pFeedback, 60}, {pSpace, 82}, {pTone, 58}, {pDepth, 38}, {pRate, .35f}, {pGrit, 26}, {pWet, 68}});
        prog("Tar Pit", {{pTimeL, q4}, {pTimeR, t4}, {pFeedback, 74}, {pSpace, 88}, {pTone, 14}, {pGrit, 60}, {pDepth, 52}, {pRate, .28f}, {pOil, 90}, {pWet, 78}});
        prog("Pads Offshore", {{pTimeL, d8}, {pTimeR, t4}, {pFeedback, 82}, {pSpace, 94}, {pTone, 74}, {pGrit, 16}, {pDepth, 42}, {pRate, .5f}, {pWet, 74}, {pOil, 60}});
        prog("Lo-Fi Lantern", {{pVoice, Vintage}, {pTimeL, e8}, {pTimeR, d8}, {pFeedback, 50}, {pTone, 34}, {pGrit, 46}, {pDepth, 58}, {pRate, 1.1f}, {pOil, 75}});
        prog("Burning Well", {{pVoice, Vintage}, {pTimeL, e8}, {pTimeR, t4}, {pFeedback, 62}, {pGrit, 92}, {pTone, 52}, {pWet, 58}, {pDepth, 36}});
        prog("Thin Air", {{pTimeL, d16}, {pTimeR, d8}, {pFeedback, 60}, {pTone, 96}, {pGrit, 20}, {pDepth, 30}, {pWet, 62}});
        prog("One Then Two", {{pRoute, Mono}, {pSpace, 42}, {pTimeL, e8}, {pTimeR, d8}, {pFeedback, 48}, {pTone, 58}, {pWet, 62}});
        prog("Send: All Oil", {{pDry, 0}, {pWet, 100}, {pTimeL, d8}, {pTimeR, e8}, {pFeedback, 50}, {pSpace, 58}});
        prog("Endless Field", {{pTimeL, q4}, {pTimeR, q4}, {pFeedback, 100}, {pSpace, 70}, {pTone, 56}, {pGrit, 22}, {pDepth, 40}, {pWet, 54}});
        // bent
        prog("Bent: Loose Belt", {{bBend, 1}, {bSlip, 70}, {bDrag, 40}, {pFeedback, 52}, {pTimeL, d8}, {pTimeR, e8}, {pDepth, 40}});
        prog("Bent: Backflow", {{bBend, 1}, {bSwap, 85}, {bGear, Back}, {pFeedback, 48}, {pTimeL, q4}, {pTimeR, d8}, {pSpace, 64}, {pWet, 72}});
        prog("Bent: Low Gear", {{bBend, 1}, {bSwap, 65}, {bGear, Half}, {pFeedback, 58}, {pTone, 48}, {pTimeL, d8}, {pTimeR, q4}});
        prog("Bent: Fireworks", {{bBend, 1}, {bSwap, 60}, {bGear, Double}, {bSpark, 45}, {pFeedback, 62}, {pTone, 72}, {pSpace, 76}, {pTimeL, e8}, {pTimeR, d8}, {pWet, 56}});
        prog("Bent: Spill", {{bBend, 1}, {bFlood, 80}, {bLeak, 45}, {pFeedback, 40}, {pTone, 36}, {pOil, 80}, {pSpace, 70}, {pTimeL, d8}, {pTimeR, e8}});
    }
};
GC_PLUGIN_ENTRY(Gusherz)
