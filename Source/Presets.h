#pragma once
// Factory presets — the same Resources/presets.json the web version uses, compiled in as binary data.
#include <juce_core/juce_core.h>
#include "BinaryData.h"
#include "Params.h"

namespace vr
{
inline const char* typeKey (int t)
{
    return t == kT73 ? "pre73" : t == kT76 ? "fet76" : t == kT3A ? "opto3a" : t == kT610 ? "tube610" : t == kT2A ? "opto2a" : t == kOTA ? "otacomp" : "";
}
inline int typeFromKey (const juce::String& k)
{
    return k == "pre73" ? kT73 : k == "fet76" ? kT76 : k == "opto3a" ? kT3A : k == "tube610" ? kT610 : k == "opto2a" ? kT2A : k == "otacomp" ? kOTA : kEmpty;
}

class PresetBank
{
public:
    PresetBank() { root = juce::JSON::parse (juce::String::fromUTF8 (VRData::presets_json, VRData::presets_jsonSize)); }

    int numModule (int type) const { auto* a = moduleArray (type); return a ? a->size() : 0; }
    juce::String moduleName (int type, int i) const { auto* a = moduleArray (type); return a && juce::isPositiveAndBelow (i, a->size()) ? (*a)[i]["name"].toString() : juce::String(); }
    juce::var moduleValues (int type, int i) const { auto* a = moduleArray (type); return a && juce::isPositiveAndBelow (i, a->size()) ? (*a)[i]["p"] : juce::var(); }
    juce::var moduleValuesByName (int type, const juce::String& name) const
    {
        if (auto* a = moduleArray (type)) for (auto& e : *a) if (e["name"].toString() == name) return e["p"];
        return {};
    }
    int numRack() const { auto* a = root["rack"].getArray(); return a ? a->size() : 0; }
    juce::String rackName (int i) const { auto* a = root["rack"].getArray(); return a && juce::isPositiveAndBelow (i, a->size()) ? (*a)[i]["name"].toString() : juce::String(); }
    juce::var rackSlots (int i) const { auto* a = root["rack"].getArray(); return a && juce::isPositiveAndBelow (i, a->size()) ? (*a)[i]["slots"] : juce::var(); }

    // JSON keys (web names) → per-slot parameter suffix and plain value
    static std::vector<std::pair<const char*, float>> toParams (int type, const juce::var& p)
    {
        std::vector<std::pair<const char*, float>> out;
        auto* obj = p.getDynamicObject();
        if (obj == nullptr) return out;
        struct K { const char* key; const char* suffix; };
        static const K k73[] = { { "variant", id::p73Variant }, { "mic", id::p73Mic }, { "phase", id::p73Phase }, { "hpf", id::p73Hpf },
            { "lowFreq", id::p73LowF }, { "lowGain", id::p73LowG }, { "midFreq", id::p73MidF }, { "midGain", id::p73MidG }, { "hiQ", id::p73HiQ },
            { "highFreq", id::p73HighF }, { "highGain", id::p73HighG }, { "lpf", id::p73Lpf }, { "eqIn", id::p73EqIn }, { "output", id::p73Out },
            { "analog", id::p73Analog }, { "cont", id::p73Cont }, { "hpfHz", id::p73HpfHz }, { "lowHz", id::p73LowHz }, { "midHz", id::p73MidHz },
            { "highHz", id::p73HighHz }, { "lpfHz", id::p73LpfHz }, { "inX", id::c73InX }, { "amp", id::c73Amp }, { "outX", id::c73OutX },
            { "bias", id::c73Bias }, { "headroom", id::c73Headroom }, { "iron", id::c73Iron }, { "age", id::c73Age }, { "noise", id::c73Noise } };
        static const K k76[] = { { "variant", id::f76Variant }, { "input", id::f76In }, { "output", id::f76Out }, { "attack", id::f76Atk },
            { "release", id::f76Rel }, { "ratio", id::f76Ratio }, { "analog", id::f76Analog }, { "fet", id::c76Fet }, { "inX", id::c76InX },
            { "out", id::c76Out }, { "bias", id::c76Bias }, { "headroom", id::c76Headroom }, { "detector", id::c76Detector }, { "iron", id::c76Iron },
            { "age", id::c76Age }, { "noise", id::c76Noise }, { "mode", id::f76Mode }, { "scHpf", id::f76ScHpf }, { "dry", id::f76Dry } };
        static const K k3a[] = { { "peak", id::o3Peak }, { "gain", id::o3Gain }, { "limit", id::o3Limit }, { "hf", id::o3Hf }, { "analog", id::o3Analog },
            { "cont", id::o3Cont }, { "scHz", id::o3ScHz }, { "cell", id::c3aCell }, { "amp", id::c3aAmp }, { "outX", id::c3aOutX },
            { "memory", id::c3aMemory }, { "headroom", id::c3aHeadroom }, { "iron", id::c3aIron }, { "age", id::c3aAge }, { "noise", id::c3aNoise } };
        static const K k610[] = { { "variant", id::t6Variant }, { "input", id::t6Input }, { "imp", id::t6Imp }, { "gain", id::t6Gain }, { "level", id::t6Level },
            { "lowFreq", id::t6LowF }, { "highFreq", id::t6HighF }, { "eqIn", id::t6EqIn }, { "phase", id::t6Phase }, { "output", id::t6Out },
            { "analog", id::t6Analog }, { "tube", id::c6Tube }, { "inX", id::c6InX }, { "outX", id::c6OutX }, { "bias", id::c6Bias },
            { "headroom", id::c6Headroom }, { "iron", id::c6Iron }, { "age", id::c6Age }, { "noise", id::c6Noise } };
        static const K k2a[] = { { "variant", id::o2Variant }, { "peak", id::o2Peak }, { "gain", id::o2Gain }, { "limit", id::o2Limit }, { "rel", id::o2Fast },
            { "emph", id::o2Emph }, { "dry", id::o2Dry }, { "analog", id::o2Analog }, { "cell", id::c2aCell }, { "tube", id::c2aTube }, { "outX", id::c2aOutX },
            { "memory", id::c2aMemory }, { "bias", id::c2aBias }, { "headroom", id::c2aHeadroom }, { "iron", id::c2aIron }, { "age", id::c2aAge }, { "noise", id::c2aNoise } };
        static const K kOt[] = { { "sens", id::otSens }, { "output", id::otOut }, { "attack", id::otFast }, { "tone", id::otTone }, { "dry", id::otDry },
            { "analog", id::otAnalog }, { "ota", id::cotOta }, { "buf", id::cotBuf }, { "bias", id::cotBias }, { "headroom", id::cotHeadroom },
            { "age", id::cotAge }, { "noise", id::cotNoise } };
        auto run = [&] (const K* ks, size_t n)
        {
            for (size_t i = 0; i < n; ++i)
                if (obj->hasProperty (ks[i].key)) out.push_back ({ ks[i].suffix, (float) (double) obj->getProperty (ks[i].key) });
        };
        if (type == kT73)
        {
            run (k73, std::size (k73));
            if (obj->hasProperty ("gain"))   // web stores front-panel dB; the plugin stores the 5 dB step index
            {
                const bool mic = obj->hasProperty ("mic") && (bool) obj->getProperty ("mic");
                const int g = (int) obj->getProperty ("gain");
                out.push_back ({ id::p73Gain, (float) (mic ? (g - 20) / 5 : (g + 10) / 5) });
            }
        }
        else if (type == kT76) run (k76, std::size (k76));
        else if (type == kT3A) run (k3a, std::size (k3a));
        else if (type == kT610)
        {
            run (k610, std::size (k610));
            // web stores shelf gains in dB; the plugin stores the step index
            if (obj->hasProperty ("lowGain"))  out.push_back ({ id::t6LowG,  (float) spec::step610Index ((double) obj->getProperty ("lowGain")) });
            if (obj->hasProperty ("highGain")) out.push_back ({ id::t6HighG, (float) spec::step610Index ((double) obj->getProperty ("highGain")) });
        }
        else if (type == kT2A) run (k2a, std::size (k2a));
        else if (type == kOTA) run (kOt, std::size (kOt));
        return out;
    }

private:
    const juce::Array<juce::var>* moduleArray (int type) const { return root["module"][typeKey (type)].getArray(); }
    juce::var root;
};
} // namespace vr
