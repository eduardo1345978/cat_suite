#include "PinballEngine.h"

using namespace juce;

namespace pinball
{
StringArray soundNames()    { return { "Mallet", "Bell", "Pluck", "Glass", "Chip" }; }
StringArray scaleNames()    { return { "Major", "Minor", "Pentatonic", "Minor Pentatonic", "Dorian", "Japanese (In)", "Whole Tone" }; }
StringArray keyNames()      { return { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; }
StringArray quantizeNames() { return { "Off (free)", "1/16", "1/8" }; }
StringArray flipNames()     { return { "Every beat", "Every 2 beats", "Every bar" }; }

namespace
{
const std::vector<int>& scale (int i)
{
    static const std::vector<int> s[] = { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 },
                                          { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 5, 7, 8 }, { 0, 2, 4, 6, 8, 10 } };
    return s[jlimit (0, 6, i)];
}
constexpr double twoPi = MathConstants<double>::twoPi;
}

StringArray Engine::layoutNames() { return { "Classic", "Spiral", "Garden", "Ladder", "Diamond", "Rain" }; }

Engine::Engine()
{
    held.reserve (128);
    setLayout (0);
}

void Engine::setLayout (int layout)
{
    std::vector<std::array<float, 3>> b;     // x, y, radius
    switch (layout)
    {
        case 1:   // a spiral of small bumpers
            for (int i = 0; i < 14; ++i) { const float a = (float) i * 0.75f, r = 0.08f + (float) i * 0.022f; b.push_back ({ 0.5f + r * std::cos (a), 0.55f + r * std::sin (a), 0.035f }); }
            break;
        case 2:   // a garden: big round ones, scattered
            b = { { 0.25f, 0.30f, 0.07f }, { 0.70f, 0.28f, 0.06f }, { 0.48f, 0.52f, 0.08f }, { 0.20f, 0.70f, 0.06f }, { 0.78f, 0.66f, 0.07f },
                  { 0.40f, 0.86f, 0.05f }, { 0.64f, 0.95f, 0.05f } };
            break;
        case 3:   // a ladder: every height a step of the scale
            for (int i = 0; i < 12; ++i) b.push_back ({ (i % 2 == 0) ? 0.3f : 0.7f, 0.18f + (float) i * 0.075f, 0.04f });
            break;
        case 4:   // a diamond
            for (int row = 0; row < 5; ++row)
                for (int c = 0; c <= (row < 3 ? row : 4 - row); ++c)
                {
                    const int n = row < 3 ? row : 4 - row;
                    b.push_back ({ 0.5f + ((float) c - (float) n * 0.5f) * 0.18f, 0.25f + (float) row * 0.17f, 0.045f });
                }
            break;
        case 5:   // rain: many tiny ones
            for (int i = 0; i < 20; ++i) b.push_back ({ 0.12f + (float) ((i * 7) % 10) * 0.085f, 0.15f + (float) (i / 2) * 0.08f, 0.022f });
            break;
        default:  // classic: three pop bumpers at the top, two on the sides, a few lower
            b = { { 0.35f, 0.32f, 0.06f }, { 0.65f, 0.32f, 0.06f }, { 0.50f, 0.20f, 0.06f }, { 0.18f, 0.55f, 0.045f }, { 0.82f, 0.55f, 0.045f },
                  { 0.50f, 0.62f, 0.05f }, { 0.30f, 0.85f, 0.04f }, { 0.70f, 0.85f, 0.04f } };
            break;
    }
    for (int i = 0; i < maxBumpers; ++i)
    {
        auto& bp = bumpers[(size_t) i];
        if (i < (int) b.size()) { bp.x = b[(size_t) i][0]; bp.y = b[(size_t) i][1]; bp.r = b[(size_t) i][2]; bp.on = true; }
        else bp.on = false;
    }
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    verb.setSampleRate (sr);
    outS.reset (sr, 0.05);
    outS.setCurrentAndTargetValue (1.0f);
    reset();
}

void Engine::reset()
{
    for (auto& b : balls) b = {};
    for (auto& v : voices) v.active = false;
    for (auto& p : pending) p.on = false;
    numOffs = 0;
    held.clear();
    beats = 0.0; stepAcc = 0.0; lastBeat = -1;
    cooldown.fill (0.0f);
    verb.reset();
    thumpEnv = 0.0f;
}

int Engine::noteForHeight (float y, const Settings& s, const std::vector<int>& h) const
{
    const int deg = jlimit (0, 13, roundToInt ((tableH - y) / tableH * 13.0f));
    if (s.chordFollow && ! h.empty())
    {
        // the chord you hold: its notes (as pitch classes, from C3 up), climbing octaves as the bumpers get higher
        std::array<int, 12> pcs {}; int n = 0;
        for (int x : h) { const int pc = x % 12; bool dup = false; for (int i = 0; i < n; ++i) dup = dup || pcs[(size_t) i] == pc; if (! dup) pcs[(size_t) n++] = pc; }
        std::sort (pcs.begin(), pcs.begin() + n);
        return jlimit (0, 127, 48 + pcs[(size_t) (deg % n)] + 12 * (deg / n) + 12 * s.octave);
    }
    const auto& sc = scale (s.scale);
    const int n = (int) sc.size();
    return jlimit (0, 127, 48 + s.key + 12 * s.octave + sc[(size_t) (deg % n)] + 12 * (deg / n));
}

void Engine::launch (Ball& b, bool plunger)
{
    b.alive = true;
    if (plunger) { b.x = 0.93f; b.y = tableH - 0.06f; b.vx = -0.25f - rng.nextFloat() * 0.45f; b.vy = -(2.5f + rng.nextFloat() * 0.5f); }
    else { b.x = 0.2f + rng.nextFloat() * 0.6f; b.y = 0.08f; b.vx = (rng.nextFloat() - 0.5f) * 0.8f; b.vy = 0.0f; }
}

void Engine::startVoice (int note, float vel, float pan, const Settings& s)
{
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.active) { v = &x; break; }
    if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.amp < v->amp) v = &x; }
    v->active = true; v->note = note; v->vel = vel; v->pan = pan; v->env = 0.0f; v->amp = 1.0f;
    v->ph = v->ph2 = v->ph3 = 0.0; v->hz = 440.0 * std::pow (2.0, (note - 69) / 12.0); v->sound = s.sound;
    const double seconds = 0.12 + s.decay * s.decay * 2.5 * (s.sound == 1 ? 1.6 : 1.0);
    v->decay = (float) std::exp (-6.9 / (seconds * sr));
    if (s.sound == 2)
    {
        v->ksLen = jlimit (4, 2047, (int) (sr / v->hz));
        for (int i = 0; i < v->ksLen; ++i) v->ks[(size_t) i] = (rng.nextFloat() * 2.0f - 1.0f) * vel;
        v->ksPos = 0; v->ksLast = 0.0f;
    }
}

void Engine::hit (int note, float vel, float pan, const Settings& s, MidiBuffer* out, int pos, int)
{
    ++hits;
    if (s.quantize > 0)
    {
        // wait for the next 1/16 (or 1/8) - the ball's timing is free, the music's is tight
        const double grid = s.quantize == 1 ? 0.25 : 0.5;
        const double next = std::ceil (beats / grid - 1e-9) * grid;
        const int wait = roundToInt ((next - beats) / (s.bpm / 60.0 / sr));
        if (wait > 0)    // (+1: the waiting notes are counted down later in this same sample)
            for (auto& p : pending) if (! p.on) { p = { true, wait + 1, note, vel, pan }; return; }
    }
    startVoice (note, vel, pan, s);
    if (out != nullptr)
    {
        out->addEvent (MidiMessage::noteOn (1, note, vel), pos);
        if (numOffs < (int) noteOffs.size()) noteOffs[(size_t) numOffs++] = { (int) (0.15 * sr), note };
    }
}

void Engine::physicsStep (const Settings& s, float dt, MidiBuffer* out, int pos, int stepSamples)
{
    const float e = jlimit (0.3f, 1.0f, s.bounce);
    for (int bi = 0; bi < maxBalls; ++bi)
    {
        auto& b = balls[(size_t) bi];
        if (! b.alive) continue;
        b.vy += s.gravity * dt;
        // the bottom slopes down to the middle (towards the flippers and the gap)
        if (b.y > tableH - 0.18f && std::abs (b.x - 0.5f) > gapHalf) b.vx += (b.x < 0.5f ? 1.0f : -1.0f) * 2.2f * dt;
        b.x += b.vx * dt; b.y += b.vy * dt;
        if (b.x < ballR) { b.x = ballR; b.vx = std::abs (b.vx) * e; }
        if (b.x > tableW - ballR) { b.x = tableW - ballR; b.vx = -std::abs (b.vx) * e; }
        if (b.y < ballR) { b.y = ballR; b.vy = std::abs (b.vy) * e; }
        if (b.y > tableH - ballR)
        {
            if (std::abs (b.x - 0.5f) < gapHalf) { b.alive = false; b.respawnBar = (int) std::floor (beats / 4.0) + 1; continue; }   // drained
            b.y = tableH - ballR; b.vy = -std::abs (b.vy) * e * 0.6f;
        }
        for (int k = 0; k < maxBumpers; ++k)
        {
            auto& bp = bumpers[(size_t) k];
            if (! bp.on.load()) continue;
            const float cx = bp.x.load(), cy = bp.y.load(), r = bp.r.load();
            const float dx = b.x - cx, dy = b.y - cy, d = std::sqrt (dx * dx + dy * dy);
            if (d >= r + ballR || d < 1e-6f) continue;
            const float nx = dx / d, ny = dy / d, vn = b.vx * nx + b.vy * ny;
            b.x = cx + nx * (r + ballR); b.y = cy + ny * (r + ballR);
            if (vn >= 0.0f) continue;
            // bounce off, and the bumper "pops" (a little push, like a real pop bumper)
            b.vx -= (1.0f + e) * vn * nx; b.vy -= (1.0f + e) * vn * ny;
            b.vx += nx * 0.35f; b.vy += ny * 0.35f;
            if (cooldown[(size_t) k] <= 0.0f)
            {
                cooldown[(size_t) k] = 0.06f;
                bp.flash = 1.0f;
                const float vel = jlimit (0.15f, 1.0f, -vn / 2.5f);
                hit (bp.note.load(), vel, cx, s, out, pos, stepSamples);
                score += 100 * (1 + combo.load());
                combo = jmin (99, combo.load() + 1); comboT = 1500;
            }
        }
        // balls bump each other
        for (int bj = bi + 1; bj < maxBalls; ++bj)
        {
            auto& o = balls[(size_t) bj];
            if (! o.alive) continue;
            const float dx = o.x - b.x, dy = o.y - b.y, d = std::sqrt (dx * dx + dy * dy);
            if (d >= 2 * ballR || d < 1e-6f) continue;
            const float nx = dx / d, ny = dy / d, rel = (o.vx - b.vx) * nx + (o.vy - b.vy) * ny;
            if (rel < 0.0f) { b.vx += rel * nx; b.vy += rel * ny; o.vx -= rel * nx; o.vy -= rel * ny; }
        }
        const float sp = std::sqrt (b.vx * b.vx + b.vy * b.vy);
        if (sp > 4.0f) { b.vx *= 4.0f / sp; b.vy *= 4.0f / sp; }
    }
    for (auto& c : cooldown) c -= dt;
    for (auto& bp : bumpers) bp.flash = bp.flash.load() * 0.993f;
    if (comboT > 0 && --comboT == 0) combo = 0;
}

void Engine::process (AudioBuffer<float>& buffer, const MidiBuffer& in, MidiBuffer* out, const Settings& s)
{
    const int n = buffer.getNumSamples();
    buffer.clear();
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    const double inc = s.bpm / 60.0 / sr;
    const int stepSamples = jmax (1, (int) (sr / 1000.0));
    const double flipLen = s.flip == 0 ? 1.0 : s.flip == 1 ? 2.0 : 4.0;
    outS.setTargetValue (Decibels::decibelsToGain (s.outDb));

    // the notes the bumpers play (from their height, the scale or the held chord)
    std::sort (held.begin(), held.end());
    for (auto& bp : bumpers) if (bp.on.load()) bp.note = noteForHeight (bp.y.load(), s, held);

    // how many balls are in play
    int alive = 0;
    for (auto& b : balls) alive += (b.alive || b.respawnBar >= 0) ? 1 : 0;
    for (int i = 0; i < maxBalls && alive < s.balls; ++i) if (! balls[(size_t) i].alive && balls[(size_t) i].respawnBar < 0) { launch (balls[(size_t) i], true); ++alive; }
    for (int i = maxBalls; --i >= 0 && alive > s.balls;) if (balls[(size_t) i].alive || balls[(size_t) i].respawnBar >= 0) { balls[(size_t) i] = {}; --alive; }
    if (dropRequest.exchange (false)) for (auto& b : balls) if (! b.alive) { launch (b, false); b.respawnBar = -1; break; }
    if (tiltRequest.exchange (false)) for (auto& b : balls) if (b.alive) { b.vx += (rng.nextFloat() - 0.5f) * 3.0f; b.vy -= rng.nextFloat() * 2.0f; }

    auto it = in.cbegin();
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        for (; it != in.cend() && (*it).samplePosition <= i; ++it)
        {
            const auto m = (*it).getMessage();
            if (m.isNoteOn()) { if (std::find (held.begin(), held.end(), m.getNoteNumber()) == held.end() && held.size() < held.capacity()) held.push_back (m.getNoteNumber()); }
            else if (m.isNoteOff()) held.erase (std::remove (held.begin(), held.end(), m.getNoteNumber()), held.end());
        }
        // the clock: the flippers on the beat, drained balls back on the next bar
        if (s.playing) beats = s.ppq + i * inc; else beats += inc;
        const long long fb = (long long) std::floor (beats / flipLen + 1e-9);
        if (fb != lastBeat)
        {
            lastBeat = fb;
            flipFlash = flipFlash.load() + 1;
            if (s.thump > 0.0f) { thumpEnv = 1.0f; thumpPh = 0.0; }
            for (auto& b : balls)
                if (b.alive && b.y > tableH * 0.72f)
                {
                    b.vy = -(2.0f + rng.nextFloat() * 0.7f) * std::sqrt (s.gravity / 1.2f);
                    b.vx = (0.5f - b.x) * 1.4f + (rng.nextFloat() - 0.5f) * 1.4f;
                }
            const int bar = (int) std::floor (beats / 4.0);
            for (auto& b : balls) if (! b.alive && b.respawnBar >= 0 && bar >= b.respawnBar) { launch (b, true); b.respawnBar = -1; }
        }
        // the physics: 1000 steps a second
        stepAcc += 1.0;
        if (stepAcc >= stepSamples) { stepAcc -= stepSamples; physicsStep (s, 0.001f * s.speed, out, i, stepSamples); }

        for (auto& p : pending)
            if (p.on && --p.wait <= 0)
            {
                p.on = false;
                startVoice (p.note, p.vel, p.pan, s);
                if (out != nullptr) { out->addEvent (MidiMessage::noteOn (1, p.note, p.vel), i); if (numOffs < (int) noteOffs.size()) noteOffs[(size_t) numOffs++] = { (int) (0.15 * sr), p.note }; }
            }
        for (int k = 0; k < numOffs;)
        {
            if (--noteOffs[(size_t) k].first <= 0) { if (out != nullptr) out->addEvent (MidiMessage::noteOff (1, noteOffs[(size_t) k].second), i); noteOffs[(size_t) k] = noteOffs[(size_t) --numOffs]; }
            else ++k;
        }

        // the voices
        float l = 0.0f, r = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            v.env = jmin (1.0f, v.env + 1.0f / (0.002f * (float) sr));
            v.amp *= v.decay;
            if (v.amp < 0.0005f) { v.active = false; continue; }
            const double dt = v.hz / sr;
            float o = 0.0f;
            switch (v.sound)
            {
                case 1:   // bell: FM, the brightness fades faster than the tone
                    o = (float) std::sin (twoPi * v.ph + 2.5 * v.amp * std::sin (twoPi * v.ph2));
                    v.ph += dt; v.ph2 += dt * 3.5;
                    break;
                case 2:   // pluck: a little string
                {
                    const int nx = (v.ksPos + 1) % v.ksLen;
                    const float y = 0.5f * (v.ks[(size_t) v.ksPos] + v.ks[(size_t) nx]) * 0.996f;
                    o = v.ks[(size_t) v.ksPos];
                    v.ks[(size_t) v.ksPos] = y;
                    v.ksPos = nx;
                    o *= 1.4f;
                    break;
                }
                case 3:   // glass: a few out-of-tune partials (like a glass or a metal bar)
                    o = (float) (std::sin (twoPi * v.ph) + 0.5 * std::sin (twoPi * v.ph2) * v.amp + 0.25 * std::sin (twoPi * v.ph3) * v.amp * v.amp);
                    v.ph += dt; v.ph2 += dt * 2.76; v.ph3 += dt * 5.40;
                    o *= 0.6f;
                    break;
                case 4:   // chip
                    o = std::fmod (v.ph, 1.0) < 0.25 ? 0.5f : -0.5f;
                    v.ph += dt;
                    break;
                default:  // mallet: a sine and a fast-fading 4th partial (a marimba-ish knock)
                    o = (float) (std::sin (twoPi * v.ph) + 0.4 * std::sin (twoPi * v.ph * 4.0) * v.amp * v.amp);
                    v.ph += dt;
                    break;
            }
            v.ph = std::fmod (v.ph, 1.0); v.ph2 = std::fmod (v.ph2, 1.0); v.ph3 = std::fmod (v.ph3, 1.0);
            const float y = o * v.amp * v.env * v.vel * 0.16f;
            l += y * std::sqrt (1.0f - v.pan); r += y * std::sqrt (v.pan);
        }
        if (thumpEnv > 0.0005f)
        {
            // the thump: a sine that drops in pitch, like a soft kick drum
            const double hz = 45.0 + 90.0 * thumpEnv * thumpEnv;
            thumpPh += hz / sr;
            const float t = (float) std::sin (twoPi * thumpPh) * thumpEnv * s.thump * 0.4f;
            l += t; r += t;
            thumpEnv *= (float) std::exp (-1.0 / (0.12 * sr));
        }
        L[i] = l;
        if (R != nullptr) R[i] = r; else L[i] = 0.5f * (l + r);
    }
    if (R != nullptr && s.reverb > 0.001f)
    {
        Reverb::Parameters rp; rp.roomSize = 0.6f + 0.35f * s.reverb; rp.damping = 0.5f; rp.wetLevel = s.reverb * 0.45f; rp.dryLevel = 1.0f; rp.width = 1.0f;
        verb.setParameters (rp);
        verb.processStereo (L, R, n);
    }
    for (int i = 0; i < n; ++i)
    {
        const float g = outS.getNextValue();
        L[i] *= g; if (R != nullptr) R[i] *= g;
        peak = jmax (peak, std::abs (L[i]), R != nullptr ? std::abs (R[i]) : 0.0f);
    }
    level = peak;
    for (int i = 0; i < maxBalls; ++i)
    {
        const auto& b = balls[(size_t) i];
        ballView[(size_t) i].alive = b.alive; ballView[(size_t) i].x = b.x; ballView[(size_t) i].y = b.y;
    }
}
} // namespace pinball
