#pragma once

#include "Materials.h"
#include "PlanTypes.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace IDs
{
    inline constexpr const char* roomWidth     = "roomWidth";
    inline constexpr const char* roomDepth     = "roomDepth";
    inline constexpr const char* roomHeight    = "roomHeight";
    inline constexpr const char* srcX          = "srcX";
    inline constexpr const char* srcY          = "srcY";
    inline constexpr const char* srcZ          = "srcZ";
    inline constexpr const char* lisX          = "lisX";
    inline constexpr const char* lisY          = "lisY";
    inline constexpr const char* lisZ          = "lisZ";
    inline constexpr const char* ismOrder      = "ismOrder";
    inline constexpr const char* wallBeta      = "wallBeta";
    // Per-face Habets coefficients (editor Per-wall β + host-automatable).
    // Mapping: β_i = wallBeta * (wallBetaFace_i / 0.98). Existing Wall Beta
    // slider still scales all six faces; each face is a relative trim from 0.98.
    inline constexpr const char* wallBetaL     = "wallBetaL";
    inline constexpr const char* wallBetaR     = "wallBetaR";
    inline constexpr const char* wallBetaF     = "wallBetaF";
    inline constexpr const char* wallBetaB     = "wallBetaB";
    inline constexpr const char* wallBetaFloor = "wallBetaFloor";
    inline constexpr const char* wallBetaCeil  = "wallBetaCeil";
    inline constexpr const char* airAbsorption = "airAbsorption";
    inline constexpr const char* rt60          = "rt60";
    inline constexpr const char* earlyLateMix  = "earlyLateMix";
    // dB trims on the two buses. The earlyLateMix id stays; these do not replace it.
    inline constexpr const char* earlyLevel    = "earlyLevel";
    inline constexpr const char* lateLevel     = "lateLevel";
    inline constexpr const char* dryWet        = "dryWet";
    inline constexpr const char* preDelay      = "preDelay";
    inline constexpr const char* hfDamping     = "hfDamping";
    inline constexpr const char* modulation    = "modulation";
    inline constexpr const char* lateWidth     = "lateWidth";
    inline constexpr const char* randomizeIsm  = "randomizeIsm";
    inline constexpr const char* bypass        = "bypass";
    inline constexpr const char* outputGain    = "outputGain";
    // planShape is geometry-dirty (Fan / Ellipse / Horseshoe piecewise wall ISM).
    // ceilingType is geometry-dirty (vault Z lattice + scatter) and also late (FDN colour).
    inline constexpr const char* planShape     = "planShape";
    inline constexpr const char* ceilingType   = "ceilingType";
    // ER-only concave focus / Barron aim. Hidden from the official editor; host-automatable.
    inline constexpr const char* ceilingFocus  = "ceilingFocus";
    inline constexpr const char* ceilingAim    = "ceilingAim";
    // D′: s(f) scatter + last-order/scattered → FDN inject. Inject scale stays 0.16.
    inline constexpr const char* scatter       = "scatter";
    inline constexpr const char* fdnInject     = "fdnInject";
    // F: optional binaural monitor. Default OFF — must not change main-bus hash.
    inline constexpr const char* binauralMonitor = "binauralMonitor";
    // G: T60(f) tilt. Distinct from ceilingColor / Focus / Aim. Default 1 = identity.
    inline constexpr const char* t60Lo         = "t60Lo";
    inline constexpr const char* t60Hi         = "t60Hi";
    inline constexpr const char* matL          = "matL";
    inline constexpr const char* matR          = "matR";
    inline constexpr const char* matF          = "matF";
    inline constexpr const char* matB          = "matB";
    inline constexpr const char* matFloor      = "matFloor";
    inline constexpr const char* matCeil       = "matCeil";
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto floatParam = [] (const char* id, const juce::String& name,
                          float minV, float maxV, float def,
                          const juce::String& suffix,
                          float skew = 1.0f,
                          int decimals = 2)
    {
        NormalisableRange<float> range (minV, maxV);
        if (std::abs (skew - 1.0f) > 1.0e-4f)
            range.skew = skew;
        const auto attrs = AudioParameterFloatAttributes()
            .withLabel (suffix)
            .withStringFromValueFunction ([decimals] (float v, int)
                                          { return juce::String (v, decimals); })
            .withValueFromStringFunction ([] (const String& s)
                                          { return s.getFloatValue(); });
        return std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, range, def, attrs);
    };

    // Host-facing names are English-only — many VST3/AU hosts corrupt non-ASCII names.
    // W/D 2–24 m: booth (~2 m) through 20 m+ halls with a little headroom (20 was tight).
    // H 2–14 m: 12 m halls are no longer pinned to the old ceiling cap.
    p.push_back (floatParam (IDs::roomWidth,  "Room Width",  2.0f, 24.0f, 6.0f, "m"));
    p.push_back (floatParam (IDs::roomDepth,  "Room Depth",  2.0f, 24.0f, 4.0f, "m"));
    p.push_back (floatParam (IDs::roomHeight, "Room Height", 2.0f, 14.0f, 3.0f, "m"));

    // Position ranges follow the room maxima; rebuildEarly() clamps 5 cm inside the box.
    p.push_back (floatParam (IDs::srcX, "Source X", 0.2f, 23.8f, 2.0f, "m"));
    p.push_back (floatParam (IDs::srcY, "Source Y", 0.2f, 23.8f, 1.5f, "m"));
    p.push_back (floatParam (IDs::srcZ, "Source Z", 0.2f, 13.8f, 1.6f, "m"));
    p.push_back (floatParam (IDs::lisX, "Listener X", 0.2f, 23.8f, 4.5f, "m"));
    p.push_back (floatParam (IDs::lisY, "Listener Y", 0.2f, 23.8f, 2.8f, "m"));
    p.push_back (floatParam (IDs::lisZ, "Listener Z", 0.2f, 13.8f, 1.6f, "m"));

    p.push_back (std::make_unique<AudioParameterInt> (
        ParameterID { IDs::ismOrder, 1 }, "ISM Order", 2, 5, 3));

    p.push_back (floatParam (IDs::wallBeta, "Wall Beta", 0.80f, 0.995f, 0.98f, "", 0.45f, 3));
    p.push_back (floatParam (IDs::wallBetaL,     "Wall Beta Left",    0.80f, 0.995f, 0.98f, "", 0.45f, 3));
    p.push_back (floatParam (IDs::wallBetaR,     "Wall Beta Right",   0.80f, 0.995f, 0.98f, "", 0.45f, 3));
    p.push_back (floatParam (IDs::wallBetaF,     "Wall Beta Front",   0.80f, 0.995f, 0.98f, "", 0.45f, 3));
    p.push_back (floatParam (IDs::wallBetaB,     "Wall Beta Back",    0.80f, 0.995f, 0.98f, "", 0.45f, 3));
    p.push_back (floatParam (IDs::wallBetaFloor, "Wall Beta Floor",   0.80f, 0.995f, 0.98f, "", 0.45f, 3));
    p.push_back (floatParam (IDs::wallBetaCeil,  "Wall Beta Ceiling", 0.80f, 0.995f, 0.98f, "", 0.45f, 3));
    p.push_back (floatParam (IDs::airAbsorption, "Air Absorption", 0.0f, 0.02f, 0.0012f, "1/m", 0.40f, 4));
    p.push_back (floatParam (IDs::rt60, "RT60", 0.30f, 8.0f, fr::kDefaultRt60, "s", 0.55f, 2));
    p.push_back (floatParam (IDs::earlyLateMix, "Early/Late Mix", 0.0f, 1.0f, fr::kDefaultEarlyLateMix, "", 1.0f, 2));
    p.push_back (floatParam (IDs::earlyLevel, "Early Level", -60.0f, 12.0f, 0.0f, "dB", 1.0f, 1));
    p.push_back (floatParam (IDs::lateLevel,  "Late Level",  -60.0f, 12.0f, 0.0f, "dB", 1.0f, 1));
    p.push_back (floatParam (IDs::dryWet, "Dry/Wet", 0.0f, 1.0f, fr::kDefaultDryWet, "", 1.0f, 2));
    p.push_back (floatParam (IDs::preDelay, "Pre-Delay", 0.0f, 100.0f, 8.0f, "ms", 1.0f, 1));
    p.push_back (floatParam (IDs::hfDamping, "HF Damping", 0.0f, 1.0f, fr::kDefaultHfDamping, "", 1.0f, 2));
    p.push_back (floatParam (IDs::modulation, "Modulation", 0.0f, 1.0f, fr::kDefaultModulation, "", 1.0f, 2));
    p.push_back (floatParam (IDs::lateWidth, "Late Width", 0.50f, 1.60f, fr::kDefaultLateWidth, "", 1.0f, 2));
    p.push_back (floatParam (IDs::outputGain, "Output Gain", -24.0f, 12.0f, 0.0f, "dB", 1.0f, 1));

    p.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { IDs::randomizeIsm, 1 }, "Randomize ISM", true));
    p.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { IDs::bypass, 1 }, "Bypass", false));

    juce::StringArray shapes;
    for (int i = 0; i < fr::kNumPlanShapes; ++i)
        shapes.add (fr::kPlanShapeLabels[i]);
    p.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { IDs::planShape, 1 }, "Plan Shape", shapes, 0));

    juce::StringArray ceilings;
    for (int i = 0; i < fr::kNumCeilingTypes; ++i)
        ceilings.add (fr::kCeilingTypeLabels[i]);
    p.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { IDs::ceilingType, 1 }, "Ceiling Type", ceilings, 0));
    p.push_back (floatParam (IDs::ceilingFocus, "Ceiling Focus", 0.0f, 1.0f, 0.50f, "", 1.0f, 2));
    p.push_back (floatParam (IDs::ceilingAim,   "Ceiling Aim",   0.0f, 1.0f, 0.40f, "", 1.0f, 2));
    p.push_back (floatParam (IDs::scatter,   "Scatter",    0.0f, 1.0f, fr::kDefaultScatter, "", 1.0f, 2));
    p.push_back (floatParam (IDs::fdnInject, "FDN Inject", 0.0f, 1.0f, 1.00f, "", 1.0f, 2));
    // ID stays binauralMonitor so saved sessions load. The processor does
    // not read it. Non-automatable, and the name says so in a host list.
    p.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { IDs::binauralMonitor, 1 }, "Binaural Monitor (unused)", false,
        AudioParameterBoolAttributes().withAutomatable (false)));
    p.push_back (floatParam (IDs::t60Lo, "T60 Low",  0.50f, 1.50f, 1.00f, "", 1.0f, 2));
    p.push_back (floatParam (IDs::t60Hi, "T60 High", 0.50f, 1.50f, 1.00f, "", 1.0f, 2));

    juce::StringArray mats;
    for (int i = 0; i < fr::kNumFaceMaterials; ++i)
        mats.add (fr::kFaceMaterialLabels[i]);
    auto matChoice = [&mats] (const char* id, const juce::String& name)
    {
        return std::make_unique<AudioParameterChoice> (
            ParameterID { id, 1 }, name, mats, 0);
    };
    p.push_back (matChoice (IDs::matL,     "Material Left"));
    p.push_back (matChoice (IDs::matR,     "Material Right"));
    p.push_back (matChoice (IDs::matF,     "Material Front"));
    p.push_back (matChoice (IDs::matB,     "Material Back"));
    p.push_back (matChoice (IDs::matFloor, "Material Floor"));
    p.push_back (matChoice (IDs::matCeil,  "Material Ceiling"));

    return { p.begin(), p.end() };
}
