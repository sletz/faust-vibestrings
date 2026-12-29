#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "StringsHost.h"
#include <atomic>

// The parameters are the settings of the host, with the same numbers (StringsHost.h).
class FaustVibeStrings final : public iplug::Plugin {
public:
    explicit FaustVibeStrings(const iplug::InstanceInfo &info);
    void OnIdle() override;
    void OnParamChange(int index) override;
#if IPLUG_DSP
    void ProcessBlock(iplug::sample **in, iplug::sample **out, int frames) override;
    void ProcessMidiMsg(const iplug::IMidiMsg &msg) override;
    void OnReset() override;
#endif
    faustvibestrings::StringsHost host;

private:
    std::atomic<bool> stale{true};                     // the instrument or its mute has to change
};
