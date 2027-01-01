// The front panel: clock, tap tempo, hold, saved tempo. Drives the plugin class itself (host_sim has no tempo).
#include "../src/Gusherz.cpp"
#include <cstdio>
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Rig
{
    Gusherz g; std::vector<float> l, r; double bpm = 0;
    Rig() { g.prepare(48000, 128); set(pDepth, 0); set(pOil, 0); set(pDry, 0); set(pWet, 100); set(pFeedback, 0); }
    void set(int i, float v) { g.set(i, v); }
    std::string text(int i) { std::string s; if (!g.formatValue(i, g.get(i), s)) s = "ms"; return s; }
    void play(float sec, bool click = false)
    {
        for (int n = int(sec * 48000 / 128), k = 0; k < n; k++)
        {
            float a[128]{}, b[128]{}; if (click && k == 0) for (int i = 0; i < 48; i++) a[i] = b[i] = .3f * std::sin(3.14159f * i / 48);
            const float* in[] = {a, b}; float* out[] = {a, b};
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = 48000;
            if (bpm > 0) { c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm; }
            g.process(c); l.insert(l.end(), a, a + 128); r.insert(r.end(), b, b + 128);
        }
    }
    float echo(bool right = false) { play(1.5f); l.clear(); r.clear(); play(2.2f, true); auto& x = right ? r : l; size_t k = 0; for (size_t i = 0; i < x.size(); i++) if (std::fabs(x[i]) > std::fabs(x[k])) k = i; return (float(k) - 24) / 48; }
    void tapAt(float gap) { set(pTap, 1); play(.06f); set(pTap, 0); play(gap - .06f); }
};
static bool isMs(float a, float b) { std::printf("  %.1f ms (want %.1f)\n", a, b); return std::fabs(a - b) < 3.5f; }
int main()
{
    std::printf("MPC clock\n");
    { Rig q; q.bpm = 120; for (int z = 0; z < 6; z++) { q.set(pTimeL, zoneMs(z)); check(isMs(q.echo(), 500 * kNote[z]), kNoteName[z]); check(q.text(pTimeL) == kNoteName[z], "and the screen says so"); }
      q.bpm = 0; q.set(pTimeL, 400); check(isMs(q.echo(), 400), "no tempo from the host: the knob's own ms"); }
    { Rig q; q.bpm = 20; q.set(pTimeL, zoneMs(5)); check(isMs(q.echo(), 1500), "a quarter at 20 BPM (3 s) plays at half"); }
    std::printf("tap\n");
    { Rig q; q.set(pSync, Free); q.set(pTimeL, 400); q.play(.5f); for (int i = 0; i < 4; i++) q.tapAt(.6f); check(q.text(pTimeL) == "1/8.", "four taps in Free: the Time knobs show notes"); check(isMs(q.echo(), 450), "0.6 s taps: 1/8. = 450 ms");
      q.set(pTimeR, 200); q.play(.1f); check(q.text(pTimeL).find(" ms") != std::string::npos && isMs(q.echo(), 400), "turning a Time knob goes back to ms");
      q.set(pSync, TapTempo); q.set(pTimeL, zoneMs(5)); check(isMs(q.echo(), 600), "Sync Tap keeps the tapped tempo");
      std::vector<uint8_t> st; q.g.saveExtraState(st); Rig z; z.set(pSync, TapTempo); z.set(pTimeL, zoneMs(5)); z.g.loadExtraState(st.data(), st.size()); check(isMs(z.echo(), 600), "a saved project keeps it"); }
    { Rig q; q.set(pSync, TapTempo); q.set(pTimeL, zoneMs(5)); q.play(.5f); for (int i = 0; i < 4; i++) { q.set(pTap, 1); q.set(pTap, 0); q.play(.6f); } check(isMs(q.echo(), 600), "a tap that is over before the next block counts"); }
    { Rig q; q.bpm = 120; q.set(pTimeL, zoneMs(5)); q.play(.5f); q.tapAt(3); check(q.g.getInt(pSync) == Clock && isMs(q.echo(), 500), "Sync MPC: one tap changes nothing");
      for (int i = 0; i < 4; i++) q.tapAt(.6f); check(q.g.getInt(pSync) == TapTempo && isMs(q.echo(), 600), "a second tap takes over: Sync goes to Tap");
      q.set(pSync, Clock); check(isMs(q.echo(), 500), "and MPC takes the project tempo back"); }
    { Rig q; q.bpm = 120; q.play(.5f); for (int i = 0; i < 3; i++) { q.set(pTap, 1); q.play(.8f); q.set(pTap, 0); q.play(.3f); } check(q.g.getInt(pSync) == Clock, "long presses are no tempo"); }
    std::printf("hold\n");
    { Rig q; q.set(pSync, Free); q.set(pTimeL, 300); q.set(pTimeR, 300); q.set(pFeedback, 60); q.set(pTap, 1); q.g.reset(); q.play(.6f, true); q.play(6); q.l.clear(); q.play(1); float m = 0; for (float v : q.l) m = std::max(m, std::fabs(v)); check(m < .01f, "a project saved with Tap down does not hang"); }
    { Rig q; q.set(pSync, Free); q.set(pTimeL, 300); q.set(pTimeR, 300); q.set(pFeedback, 60); q.play(.6f, true); q.set(pTap, 1); q.play(.5f); auto rms = [&](float s) { q.l.clear(); q.play(s); double e = 0; for (float v : q.l) e += v * v; return std::sqrt(e / q.l.size()); };
      const double a = rms(3), b = rms(3); q.play(6); const double c = rms(3); std::printf("  held: %.5f, %.5f, %.5f\n", a, b, c); check(std::fabs(c / b - 1) < .02, "stays while held"); q.set(pTap, 0); q.play(4); const double d = rms(3); std::printf("  4 s after: %.7f\n", d); check(d < .02 * c, "and dies when let go"); check(q.text(pTimeL).find(" ms") != std::string::npos, "a hold is not a tap"); }
    std::printf("the touch pad: the finger's place is the value\n");
    for (float at : {.05f, .3f, .95f})
    { Rig q; q.set(pSync, TapTempo); q.set(pTimeL, zoneMs(5)); q.play(.5f); for (int i = 0; i < 4; i++) { q.set(pTouchX, .4f); q.set(pTouch, at); q.play(.05f); q.set(pTouch, at + .03f); q.play(.02f); q.set(pTouchX, 0); q.set(pTouch, 0); q.play(.535f); } check(isMs(q.echo(), 600), "taps count once each, wherever the finger lands"); }
    { float got[3]; for (int mode : {0, 1, 2}) { Rig q; q.set(pSync, Free); q.set(pTimeL, 300); q.set(pTimeR, 300); q.set(pFeedback, 60); q.play(.6f, true);
        for (int i = 0; i < 20; i++) { if (mode) q.set(pTouch, .1f + .03f * float(i % 5)); q.play(.2f); } if (mode == 2) { q.set(pTouch, 0); q.play(4); }
        q.l.clear(); q.play(1); got[mode] = 0; for (float v : q.l) got[mode] = std::max(got[mode], std::fabs(v)); }
      std::printf("  left alone %.6f, held %.6f, let go %.6f\n", got[0], got[1], got[2]);
      check(got[1] > 5 * got[0] && got[1] > 1e-3f, "a finger low on the key that wanders keeps holding"); check(got[2] < .05f * got[1], "and letting go lets go"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
