#include "FaustVibeStrings.h"
#include "IPlug_include_in_plug_src.h"
#if IPLUG_EDITOR
#include "StringsView.h"
#endif

using namespace faustvibestrings;

FaustVibeStrings::FaustVibeStrings(const InstanceInfo &info) : iplug::Plugin(info, MakeConfig(kSettings, 1)) {
    for (int k = 0; k < kSettings; ++k) {
        const Range &r = rangeOf(k);
        IParam *p = GetParam(k);
        const bool percent = !*r.unit;
        switch (k) {
        case kPlayed:
            p->InitEnum(r.name, 0, instruments(), "", IParam::kFlagCannotAutomate);
            for (int i = 0; i < instruments(); ++i) p->SetDisplayText(i, instrument(i)->name.c_str());
            break;
        case kHall: p->InitEnum(r.name, int(r.usual), int(std::size(kHalls))); for (int i = 0; i < int(std::size(kHalls)); ++i) p->SetDisplayText(i, kHalls[i]); break;
        case kArray: p->InitEnum(r.name, int(r.usual), int(std::size(kArrays))); for (int i = 0; i < int(std::size(kArrays)); ++i) p->SetDisplayText(i, kArrays[i]); break;
        case kMute: p->InitBool(r.name, false); break;
        case kArticulation: p->InitInt(r.name, 0, 0, 7); break;
        case kSwitch: p->InitInt(r.name, 0, 0, 4); break;
        default: p->InitDouble(r.name, percent ? 100 * r.usual : r.usual, percent ? 100 * r.low : r.low, percent ? 100 * r.high : r.high, percent ? 1 : r.step, percent ? "%" : r.unit);
        }
    }
    GetParam(kDynamics)->SetDisplayText(-1, "velocity");
    GetParam(kRoomLevel)->SetDisplayText(rangeOf(kRoomLevel).low, "none");
#if IPLUG_EDITOR
    mMakeGraphicsFunc = [&] { return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT)); };
    mLayoutFunc = [&](IGraphics *g) { layoutStrings(*g, *this); };
#endif
}

void FaustVibeStrings::OnParamChange(int index) {
    const bool percent = GetParam(index)->Type() == IParam::kTypeDouble && !*rangeOf(index).unit;
    host.set(index, percent ? GetParam(index)->Value() / 100 : GetParam(index)->Value());
    if (index == kPlayed || index == kMute) stale = true;
}

void FaustVibeStrings::OnIdle() {
    if (stale.exchange(false)) {
        host.refresh();
        SetLatency(host.latency());
    } else host.refresh();                             // frees the instrument before
    // What MIDI has moved: the host and the interface follow.
    for (unsigned bits = host.moved(), k = 0; bits; bits >>= 1, ++k) {
        if (!(bits & 1)) continue;
        IParam *p = GetParam(int(k));
        const bool percent = p->Type() == IParam::kTypeDouble && !*rangeOf(int(k)).unit;
        p->Set(host.get(int(k)) * (percent ? 100 : 1));
        InformHostOfParamChange(int(k), p->GetNormalized());
        SendParameterValueFromDelegate(int(k), p->GetNormalized(), true);
    }
}

#if IPLUG_DSP
void FaustVibeStrings::OnReset() {
    host.prepare(GetSampleRate(), GetBlockSize());
    SetLatency(host.latency());
}

void FaustVibeStrings::ProcessMidiMsg(const IMidiMsg &msg) { host.midi(msg.mOffset, msg.mStatus, msg.mData1, msg.mData2); }

void FaustVibeStrings::ProcessBlock(sample **, sample **out, int frames) {
    if (GetRenderingOffline()) host.refresh();         // there is time, and the interface may sleep
    host.process(out[0], out[1], frames);
}
#endif
