// The window: the instrument, its articulations, its strings with the fingers and the bow, a keyboard and the knobs.
#pragma once
#include "FaustVibeStrings.h"
#include "IControls.h"
#include <array>
#include <cmath>

using namespace iplug;
using namespace igraphics;

namespace view {
using namespace faustvibestrings;
const IColor ground{255, 31, 21, 18}, panel{255, 44, 29, 23}, line{255, 87, 59, 46}, gold{255, 226, 178, 106}, ivory{255, 243, 230, 208}, ink{255, 31, 21, 18}, faded{255, 181, 154, 133},
    off{255, 71, 48, 38}, varnish{255, 194, 98, 45}, board{255, 26, 16, 12};
constexpr float margin = 14, stringsTop = 96, stringsBottom = 286, keysTop = 296, keysBottom = 386, knobsTop = 396, nut = 46, bridge = 26;
constexpr int kFirstKnob = 100;

inline IText label(float size, const IColor &color, EAlign align = EAlign::Center) { return IText(size, color, "Roboto-Regular", align, EVAlign::Middle); }
inline std::string upper(std::string s) { if (!s.empty()) s[0] = char(std::toupper(s[0])); return s; }

/// The settings that mean something for an instrument.
inline bool available(const vs::Instrument &x, int k) {
    switch (k) {
    case kDynamics: case kBowPlace: return x.bowed();
    case kMute: return x.mutes();
    case kSwitch: return x.positions.size() > 1;
    case kKnob: case kTone: return x.electric;
    case kBridgeLevel: case kNeckLevel: return x.electric && x.circuit.blendPot > 0;
    default: return true;
    }
}
}

class StringsControl final : public IControl {
public:
    StringsControl(const IRECT &r, FaustVibeStrings &p) : IControl(r), plug(p) { mDblAsSingleClick = true; }
    bool IsDirty() override { return true; }           // the strings move by themselves

    void Draw(IGraphics &g) override {
        using namespace view;
        hits.clear();
        keys.clear();
        g.FillRect(ground, mRECT);
        now = instrument(int(plug.GetParam(kPlayed)->Value()));
        if (now != drawn) {
            drawn = now;
            for (int k = 0; k < kSettings; ++k)
                if (auto *c = GetUI()->GetControlWithTag(kFirstKnob + k)) c->SetDisabled(!available(*now, k));
        }
        header(g);
        articulations(g);
        strings(g);
        keyboard(g);
    }

    void OnMouseDown(float x, float y, const IMouseMod &) override {
        if (press(x, y)) return;
        for (const auto &h : hits) if (h.rect.Contains(x, y)) { const auto action = h.action; action(); return; }
    }
    void OnMouseDrag(float x, float y, float, float, const IMouseMod &) override { if (held >= 0) press(x, y); }
    void OnMouseUp(float, float, const IMouseMod &) override { lift(); }
    void OnPopupMenuSelection(IPopupMenu *selected, int) override {
        using namespace view;
        if (!selected || selected->GetChosenItemIdx() < 0) return;
        const int index = selected->GetChosenItemIdx();
        const auto next = instrument(index);
        const bool family = next->bowed() != now->bowed();
        give(kPlayed, index);
        give(kArticulation, 0);
        give(kSwitch, 0);
        if (family) give(kVibrato, 100 * usualOf(kVibrato, *next));
        for (int k : {kBridgeLevel, kNeckLevel}) give(k, 100 * usualOf(k, *next));
    }

private:
    struct Hit { IRECT rect; std::function<void()> action; };
    struct Key { IRECT rect; int note; bool black; };
    FaustVibeStrings &plug;
    std::shared_ptr<const vibestrings::Instrument> now, drawn;
    std::vector<Hit> hits;
    std::vector<Key> keys;
    IRECT neck;
    IPopupMenu menu;
    int held = -1;

    void give(int k, double value) {
        plug.BeginInformHostOfParamChangeFromUI(k);
        plug.SendParameterValueFromUI(k, plug.GetParam(k)->ToNormalized(value));
        plug.EndInformHostOfParamChangeFromUI(k);
        GetUI()->ForControlWithParam(k, [&](IControl *c) { c->SetValue(plug.GetParam(k)->GetNormalized()); c->SetDirty(false); });
    }
    void lift() {
        if (held >= 0) plug.host.key(held, false);
        held = -1;
    }
    bool play(int note) {
        if (note == held) return true;
        const int before = held;
        plug.host.key(held = note, true);              // the new finger first: legato
        if (before >= 0) plug.host.key(before, false);
        return true;
    }
    bool press(float x, float y) {
        using namespace view;
        if (neck.Contains(x, y) && now) {
            const auto tuning = now->file().integers("pluck/tuning");
            const int n = int(tuning.size()), s = n - 1 - std::clamp(int((y - neck.T) / neck.H() * n), 0, n - 1);
            const double at = std::clamp((x - neck.L - nut) / (neck.W() - nut - bridge), 0.f, .95f);
            return play(std::min(now->highest, int(tuning[std::size_t(s)]) + int(std::ceil(-12 * std::log2(1 - at) - .15))));
        }
        const Key *found = nullptr;
        for (const auto &k : keys) if (k.rect.Contains(x, y) && (!found || k.black)) found = &k;
        if (found) return play(found->note);
        lift();
        return false;
    }
    void button(IGraphics &g, IRECT r, const char *text, bool on, std::function<void()> action, float size = 14) {
        using namespace view;
        g.FillRoundRect(on ? gold : off, r, 5);
        g.DrawText(label(size, on ? ink : ivory), text, r);
        hits.push_back({r, std::move(action)});
    }

    void header(IGraphics &g) {
        using namespace view;
        g.DrawText(label(22, gold, EAlign::Near), "Faust VibeStrings", {margin, 6, 200, 36});
        g.DrawText(label(11, faded, EAlign::Near), "version " PLUG_VERSION_STR, {margin, 34, 200, 50});
        const IRECT box{204, 14, 530, 44};
        g.FillRoundRect(panel, box, 5);
        g.DrawRoundRect(line, box, 5);
        g.DrawText(label(17, ivory, EAlign::Near), now->name.c_str(), box.GetPadded(-10, 0, -30, 0));
        g.FillTriangle(gold, box.R - 24, 25, box.R - 12, 25, box.R - 18, 33);
        hits.push_back({box, [this, box] {
            menu.Clear();
            for (int i = 0; i < instruments(); ++i) menu.AddItem(instrument(i)->name.c_str(), -1, instrument(i) == now ? IPopupMenu::Item::kChecked : IPopupMenu::Item::kNoFlags);
            GetUI()->CreatePopupMenu(*this, menu, box);
        }});
        button(g, {540, 14, 610, 44}, "Demo", plug.host.demo(), [this] { plug.host.demo(!plug.host.demo()); });
        button(g, {616, 14, 686, 44}, "Stop", false, [this] { plug.host.stop(); });
        const std::string right = plug.host.demo() ? phrase(int(plug.GetParam(kPlayed)->Value())).title : std::to_string(int(std::lround(100 * plug.host.load()))) + " % of a core";
        g.DrawText(label(13, faded, EAlign::Far), right.c_str(), {692, 14, mRECT.R - margin, 44});
    }

    void articulations(IGraphics &g) {
        using namespace view;
        const int n = int(now->articulations.size()), chosen = std::min(n - 1, int(plug.GetParam(kArticulation)->Value()));
        const float w = (mRECT.W() - 2 * margin + 6) / float(n);
        for (int i = 0; i < n; ++i)
            button(g, {margin + i * w, 56, margin + (i + 1) * w - 6, 86}, upper(vibestrings::nameOf(now->articulations[std::size_t(i)])).c_str(), i == chosen, [this, i] { give(kArticulation, i); }, 13);
    }

    // From the nut (left) to the bridge
    void strings(IGraphics &g) {
        using namespace view;
        neck = {margin, stringsTop, mRECT.R - margin, stringsBottom};
        const auto tuning = now->file().integers("pluck/tuning");
        const int n = int(tuning.size());
        const float left = neck.L + nut, right = neck.R - bridge, h = neck.H() / float(n);
        const auto place = [&](double stop) { return left + (right - left) * float(1 - std::pow(2., -stop / 12)); };
        g.FillRoundRect(panel, neck, 6);
        g.FillRect(board, {left, neck.T, place(now->bowed() ? 28 : 20), neck.B});
        if (now->file().number("pluck/fretted") != 0.) for (int k = 1; k <= 20; ++k) g.FillRect(line, {place(k) - 1, neck.T, place(k) + .5f, neck.B});
        g.FillRect(gold, {left - 3, neck.T, left, neck.B});
        g.FillRect(gold, {right, neck.T, right + 4, neck.B});
        static const char *names[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
        const StringsPicture &p = plug.host.picture;
        for (int s = 0; s < n && s < StringsPicture::kMost; ++s) {
            const float y = neck.T + h * (float(n - s) - .5f), stop = std::max(0.f, p.stop[s].load()), from = place(stop), bow = p.bow[s].load();
            const float swing = .8f * h * std::pow(p.motion[s].load(), 1.5f);
            g.DrawLine(IColor(255, 205, 185, 162), left, y, right, y, nullptr, 1 + 1.6f * float(n - 1 - s) / float(n));
            if (swing > .5f) {
                g.PathMoveTo(from, y);
                g.PathQuadraticBezierTo((from + right) / 2, y - swing, right, y);
                g.PathQuadraticBezierTo((from + right) / 2, y + swing, from, y);
                g.PathFill(gold.WithOpacity(.4f));
            }
            if (stop > .05f) g.FillCircle(ivory, from, y, 6);
            if (std::abs(bow) > .005f) {
                const float x = right - (.03f + .12f * float(1 - plug.host.get(kBowPlace))) * (right - left);
                g.DrawLine(varnish, x - 5, y - .45f * h, x + 5, y + .45f * h, nullptr, 7);
                if (bow > 0) g.FillTriangle(ivory, x + 12, y + 4, x + 22, y + 4, x + 17, y - 5);
                else g.FillTriangle(ivory, x + 12, y - 4, x + 22, y - 4, x + 17, y + 5);
            }
            g.DrawText(label(13, faded, EAlign::Near), (std::string(names[tuning[std::size_t(s)] % 12]) + std::to_string(tuning[std::size_t(s)] / 12 - 1)).c_str(), {neck.L + 10, y - 9, left - 4, y + 9});
        }
    }

    void keyboard(IGraphics &g) {
        using namespace view;
        const auto black = [](int note) { const int k = note % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; };
        int whites = 0;
        for (int note = now->lowest; note <= now->highest; ++note) whites += !black(note);
        const float w = (mRECT.W() - 2 * margin) / float(whites);
        for (int pass = 0; pass < 2; ++pass) {
            int position = 0;
            for (int note = now->lowest; note <= now->highest; ++note) {
                const bool b = black(note);
                if (b == (pass == 1)) {
                    const float x = margin + float(position) * w;
                    const IRECT k = b ? IRECT(x - .3f * w, keysTop, x + .3f * w, keysTop + .6f * (keysBottom - keysTop)) : IRECT(x + .5f, keysTop, x + w - .5f, keysBottom);
                    g.FillRoundRect(plug.host.sounds(note) ? varnish : b ? ink : ivory, k, 3);
                    keys.push_back({k, note, b});
                }
                position += !b;
            }
        }
    }
};

inline void layoutStrings(IGraphics &g, FaustVibeStrings &plug) {
    using namespace view;
    g.LoadFont("Roboto-Regular", ROBOTO_FN);
    g.AttachCornerResizer(EUIResizerMode::Scale, false);
    g.AttachPanelBackground(ground);
    g.EnableMouseOver(true);
    g.AttachControl(new StringsControl({0, 0, PLUG_WIDTH, knobsTop - 4}, plug));
    const IVStyle style = DEFAULT_STYLE.WithColor(kBG, COLOR_TRANSPARENT).WithColor(kFG, off).WithColor(kPR, gold).WithColor(kFR, line).WithColor(kHL, IColor(60, 255, 255, 255))
        .WithColor(kSH, IColor(90, 0, 0, 0)).WithColor(kX1, gold).WithDrawShadows(false).WithLabelText(label(12.5f, faded).WithVAlign(EVAlign::Top)).WithValueText(label(12, ivory).WithVAlign(EVAlign::Bottom));
    // Hands and guitar, then the hall
    const std::vector<int> rows[] = {{kDynamics, kVibrato, kVibratoRate, kBowPlace, kMute, kBendRange, kVariation, kSwitch, kKnob, kTone, kBridgeLevel, kNeckLevel},
        {kHall, kRoomLevel, kArray, kArrayBack, kArrayHeight, kSeatAngle, kSeatDistance, kVolume}};
    const float h = (PLUG_HEIGHT - 6.f - knobsTop) / 2;
    for (int r = 0; r < 2; ++r) {
        const float w = (PLUG_WIDTH - 2 * margin + 6) / float(rows[r].size()), top = knobsTop + float(r) * h;
        for (std::size_t i = 0; i < rows[r].size(); ++i) {
            const int k = rows[r][i];
            g.AttachControl(new IVKnobControl({margin + float(i) * w, top + 4, margin + float(i + 1) * w - 6, top + h}, k, rangeOf(k).name, style), kFirstKnob + k);
        }
    }
}
