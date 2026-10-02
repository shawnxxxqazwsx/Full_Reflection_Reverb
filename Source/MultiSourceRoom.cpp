#include "MultiSourceRoom.h"
#include "PlanGeometry.h"
#include <algorithm>
#include <cmath>
#include <thread>

namespace fr {
namespace {
float finiteClamp (float x, float low, float high, float fallback) noexcept
{ return std::isfinite (x) ? clampf (x, low, high) : fallback; }
}
MultiSourceScene MultiSourceScene::defaultStereo (Vec3 center, float separation) noexcept
{
    MultiSourceScene s;
    s.sources[0] = { 1, true, { center.x - .5f * separation, center.y, center.z }, .5f, 1.f, 0.f };
    s.sources[1] = { 2, true, { center.x + .5f * separation, center.y, center.z }, .5f, 0.f, 1.f };
    return s;
}
void MultiSourceRoom::SourceRuntime::reset() noexcept
{
    ism.reset(); smear.reset(); conditioner.reset();
    routeLSm = routeRSm = injectSm = 0; primed = false;
}
void MultiSourceRoom::prepare (double fs)
{
    sampleRate_ = fs; smooth_ = 1.f - std::exp (-1.f / (.020f * float (fs)));
    tank_.prepare (fs); tank_.referenceInjection (reference_.data());
    float referenceDirection[16] {};
    encodeHoaAcnSn3d (3, 0.f, -1.f, 0.f, referenceDirection);
    reflectionNorm_ = 0;
    for (int i = 0; i < 16; ++i)
    {
        // Householder maps unit SN3D(front) onto the recovered mono inject / 4.
        reflection_[i] = .5f * referenceDirection[i] - .25f * reference_[i];
        reflectionNorm_ += reflection_[i] * reflection_[i];
    }
    for (auto& p : sources_)
    {
        p = std::make_unique<SourceRuntime>();
        p->ism.prepare (fs, 1.80f); p->smear.prepare (fs);
        tank_.prepareSource (p->conditioner);
    }
    mailboxWrite_ = 2; mailboxRead_ = 0; mailboxMiddle_.store (1, std::memory_order_relaxed);
    publicationGate_.clear (std::memory_order_relaxed);
    producerSlotIds_.fill (0); producerGeneration_ = 0;
    adoptionHold_ = 0; audioMetadata_ = {}; fdnInject_ = 1.f;
}
void MultiSourceRoom::reset() noexcept
{
    tank_.reset();
    for (auto& s : sources_) if (s) s->reset();
    adoptionHold_ = 0;
}
void MultiSourceRoom::resetStereoOnly() noexcept
{
    tank_.resetStereoOnly();
    for (int index = 0; index < kMaxSources; ++index) resetSourceHistory (index);
    clearSourceTransitionHold();
}
void MultiSourceRoom::resetTankStereoOnly() noexcept
{
    tank_.resetStereoOnly();
}
void MultiSourceRoom::resetSourceHistory (int index) noexcept
{
    if (index < 0 || index >= kMaxSources) return;
    auto& s = sources_[size_t (index)];
    if (s && (s->definition.id != 0 || s->primed)) s->reset();
}
void MultiSourceRoom::clearSourceTransitionHold() noexcept
{
    adoptionHold_ = 0;
}
Vec3 MultiSourceRoom::projectPosition (Vec3 p, const IsmConfig& c) noexcept
{
    // Match buildScene's finite room dimensions even when called directly by
    // the editor before a build. Keep the box convex during the fallback.
    const float lx = finiteClamp (c.lx, 1.5f, 30.f, 6.f);
    const float ly = finiteClamp (c.ly, 1.5f, 30.f, 4.f);
    const float lz = finiteClamp (c.lz, 1.5f, 20.f, 3.f);
    p.x = finiteClamp (p.x, .2f, lx - .2f, .5f * lx);
    p.y = finiteClamp (p.y, .2f, ly - .2f, .5f * ly);
    p.z = finiteClamp (p.z, .2f, lz - .2f, .5f * lz);
    const auto inside = [&] (float x, float y)
        { return planGeo::listenerInsideShape (c.planShape, lx, ly, x, y); };
    if (! planGeo::usesPolygonalIsm (c.planShape) || inside (p.x, p.y)) return p;

    // Preserve the existing nearest-wall projection when it also satisfies
    // the editor's inset. A polygon nudge alone can violate the box constraint.
    planGeo::clampIntoPlan (c.planShape, lx, ly, p.x, p.y);
    p.x = clampf (p.x, .2f, lx - .2f); p.y = clampf (p.y, .2f, ly - .2f);
    if (inside (p.x, p.y)) return p;

    // All supported plan loops contain their box centre. Both endpoints stay
    // in the inset box; retain only points verified inside the actual polygon.
    // This is a bounded fallback, not alternating projections that can drift.
    float inX = .5f * lx, inY = .5f * ly, outX = p.x, outY = p.y;
    for (int i = 0; i < 32; ++i)
    {
        const float x = .5f * (outX + inX), y = .5f * (outY + inY);
        if (inside (x, y)) { inX = x; inY = y; }
        else { outX = x; outY = y; }
    }
    p.x = inX; p.y = inY;
    return p;
}
std::unique_ptr<MultiSourceRoom::BuiltScene> MultiSourceRoom::buildScene
    (const IsmConfig& raw, const MultiSourceScene& scene)
{
    auto built = std::make_unique<BuiltScene>();
    built->common = raw; built->scene = scene;
    auto& c = built->common;
    c.lx = finiteClamp (c.lx, 1.5f, 30.f, 6.f);
    c.ly = finiteClamp (c.ly, 1.5f, 30.f, 4.f);
    c.lz = finiteClamp (c.lz, 1.5f, 20.f, 3.f);
    c.lis = projectPosition (c.lis, c);
    c.immersive = ImmersiveLayout::stereo;
    std::sort (built->scene.sources.begin(), built->scene.sources.end(),
               [] (const auto& a, const auto& b) { return a.id != 0 && (b.id == 0 || a.id < b.id); });
    uint32_t previousId = 0;
    for (int i = 0; i < kMaxSources; ++i)
    {
        auto& definition = built->scene.sources[size_t (i)];
        auto& src = built->source[size_t (i)];
        if (definition.id == 0 || definition.id == previousId) { definition = {}; continue; }
        previousId = definition.id;
        definition.position = projectPosition (definition.position, c);
        definition.gain = finiteClamp (definition.gain, 0.f, 4.f, .5f);
        definition.routeL = finiteClamp (definition.routeL, -4.f, 4.f, 0.f);
        definition.routeR = finiteClamp (definition.routeR, -4.f, 4.f, 0.f);
        src.definition = definition;
        auto cfg = c; cfg.src = definition.position;
        // Both objects live on the heap; no 442 KiB return temporary on the
        // geometry worker stack. Assignment copies every value into the scene
        // before the temporary owner expires; no tap pointer is retained.
        src.taps = *ImageSourceEngine::buildTapsOnHeap (cfg);
        float dx = cfg.src.x - cfg.lis.x, dy = cfg.src.y - cfg.lis.y, dz = cfg.src.z - cfg.lis.z;
        if (dx*dx + dy*dy + dz*dz < 1.e-12f) { dx = dz = 0; dy = -1; }
        encodeHoaAcnSn3d (3, dx, dy, dz, src.spatialModes.data());
        for (float& v : src.spatialModes) v *= .5f; // sum SN3D² = order+1 = 4
        const double routingPower = double (definition.routeL) * definition.routeL
                                  + double (definition.routeR) * definition.routeR;
        const double power = double (definition.gain) * definition.gain * routingPower;
        if (definition.enabled && power > 0.0)
        {
            ++built->activeSources;
            for (int t = 0; t < src.taps.count; ++t)
            {
                const auto& tap = src.taps.taps[size_t (t)];
                const double energy = .5 * power * (double (tap.gainL) * tap.gainL
                    + double (tap.gainR) * tap.gainR
                    + double (tap.diffGainL) * tap.diffGainL + double (tap.diffGainR) * tap.diffGainR
                    + double (tap.lateGainL) * tap.lateGainL + double (tap.lateGainR) * tap.lateGainR);
                built->totalReflectedWeight += energy;
                built->weightedDirX2 += energy * double (tap.dirX) * tap.dirX;
            }
        }
    }
    return built;
}
uint32_t MultiSourceRoom::publish (const BuiltScene& built, const FdnConfig& config) noexcept
{
    if (! sources_[0]) return 0;
    // Persistent ID-to-history assignment. Reordering a scene never swaps histories.
    std::array<int, kMaxSources> sourceAtSlot; sourceAtSlot.fill (-1);
    std::array<bool, kMaxSources> assigned {};
    for (int i = 0; i < kMaxSources; ++i)
    {
        const auto id = built.source[size_t (i)].definition.id;
        if (! id) continue;
        for (int slot = 0; slot < kMaxSources; ++slot)
            if (producerSlotIds_[size_t (slot)] == id)
            { sourceAtSlot[size_t (slot)] = i; assigned[size_t (i)] = true; break; }
    }
    for (int i = 0; i < kMaxSources; ++i)
        if (built.source[size_t (i)].definition.id && ! assigned[size_t (i)])
            for (int slot = 0; slot < kMaxSources; ++slot)
                if (sourceAtSlot[size_t (slot)] < 0)
                { sourceAtSlot[size_t (slot)] = i; break; }
    auto& publication = mailbox_[mailboxWrite_];
    publication = {};
    publication.metadata = { ++producerGeneration_, built.activeSources,
                            built.totalReflectedWeight, built.weightedDirX2 };
    for (int slot = 0; slot < kMaxSources; ++slot)
    {
        auto& out = publication.source[size_t (slot)];
        const int index = sourceAtSlot[size_t (slot)];
        producerSlotIds_[size_t (slot)] = index < 0 ? 0 : built.source[size_t (index)].definition.id;
        if (index < 0) continue;
        const auto& src = built.source[size_t (index)];
        out.definition = src.definition;
        float dot = 0;
        for (int i = 0; i < 16; ++i) dot += reflection_[i] * src.spatialModes[i];
        for (int i = 0; i < 16; ++i)
            out.steering[i] = 4.f * (src.spatialModes[i] - reflection_[i]
                                     * (reflectionNorm_ > 1.e-12f ? 2.f * dot / reflectionNorm_ : 0.f));
        out.handoff = src.taps.lateHandoffSeconds; out.handoffGain = src.taps.lateHandoffGain;
        out.bandEnergy = src.taps.handoffBandEnergy; out.fade = src.taps.fadeSeconds;
        out.takeover = src.taps.takeoverSeconds; out.injectScale = src.taps.injectScale;
        out.scatteredEnergy = src.taps.scatteredEnergy;
    }
    // Only the producer waits. The consumer makes one try at a block boundary.
    while (publicationGate_.test_and_set (std::memory_order_acquire)) std::this_thread::yield();
    for (int slot = 0; slot < kMaxSources; ++slot)
    {
        const int index = sourceAtSlot[size_t (slot)];
        if (index >= 0) sources_[size_t (slot)]->ism.publish (built.source[size_t (index)].taps);
        else
            for (const auto& empty : built.source)
                if (empty.definition.id == 0)
                {
                    // Retire old tap work as well as the source history. There
                    // is an unused built slot whenever a runtime slot is empty.
                    sources_[size_t (slot)]->ism.publish (empty.taps);
                    break;
                }
    }
    tank_.applyRoomScale (config);
    mailboxWrite_ = mailboxMiddle_.exchange (mailboxWrite_ | 4, std::memory_order_acq_rel) & 3;
    publicationGate_.clear (std::memory_order_release);
    return producerGeneration_;
}
void MultiSourceRoom::setConfig (const FdnConfig& c, float inject) noexcept
{
    tank_.setConfig (c); fdnInject_ = finiteClamp (inject, 0.f, 4.f, 1.f);
}
bool MultiSourceRoom::adoptPendingScene() noexcept
{
    if (adoptionHold_ > 0 || (mailboxMiddle_.load (std::memory_order_acquire) & 4) == 0) return false;
    if (publicationGate_.test_and_set (std::memory_order_acquire)) return false;
    mailboxRead_ = mailboxMiddle_.exchange (mailboxRead_, std::memory_order_acq_rel) & 3;
    const auto& publication = mailbox_[mailboxRead_];
    for (int slot = 0; slot < kMaxSources; ++slot)
    {
        auto& s = *sources_[size_t (slot)]; const auto& p = publication.source[size_t (slot)];
        if (s.definition.id != p.definition.id) s.reset();
        s.definition = p.definition; s.steering = p.steering;
        s.injectTarget = p.injectScale; s.scatteredEnergy = p.scatteredEnergy;
        tank_.setSourceHandoff (s.conditioner, p.handoff, p.bandEnergy, p.handoffGain, p.fade, p.takeover);
        s.ism.adoptPendingGeometry();
    }
    tank_.adoptPendingGeometry(); audioMetadata_ = publication.metadata;
    // All ISMs process every sample and use exactly the same 20 ms bank fade.
    // Deferring the whole publication prevents metadata outrunning a tap bank.
    adoptionHold_ = std::max (1, int (std::lround (.020 * sampleRate_)));
    publicationGate_.clear (std::memory_order_release);
    return true;
}
void MultiSourceRoom::process (const float* L, const float* R, float* erL, float* erR,
                               float* lateL, float* lateR, int n, bool adoptScene) noexcept
{
    if (! erL || ! erR || ! lateL || ! lateR || n <= 0 || ! sources_[0]) return;
    if (adoptScene) adoptPendingScene();
    for (int pos = 0; pos < n;)
    {
        const int m = std::min (kChunk, n - pos);
        std::fill_n (erL + pos, m, 0.f); std::fill_n (erR + pos, m, 0.f);
        std::array<ComplexFdn::SourceInput, kMaxSources> sends;
        // Stable ID order makes summation independent of list order and slot reuse.
        std::array<int, kMaxSources> order { 0, 1, 2, 3 };
        std::sort (order.begin(), order.end(), [this] (int a, int b)
            { return sources_[size_t (a)]->definition.id < sources_[size_t (b)]->definition.id; });
        for (int ordinal = 0; ordinal < kMaxSources; ++ordinal)
        {
            auto& s = *sources_[size_t (order[size_t (ordinal)])];
            const bool enabled = s.definition.id != 0 && s.definition.enabled;
            const float routeL = enabled ? s.definition.gain * s.definition.routeL : 0.f;
            const float routeR = enabled ? s.definition.gain * s.definition.routeR : 0.f;
            const float inject = s.injectTarget * fdnInject_;
            if (! s.primed) { s.routeLSm = routeL; s.routeRSm = routeR; s.injectSm = inject; }
            for (int i = 0; i < m; ++i)
            {
                s.routeLSm += smooth_ * (routeL - s.routeLSm);
                s.routeRSm += smooth_ * (routeR - s.routeRSm);
                const float a = L ? L[pos+i] : 0.f, b = R ? R[pos+i] : a;
                s.input[size_t (i)] = s.routeLSm * a + s.routeRSm * b;
            }
            // Empty slots only advance zero-filled ISM history. Keeping them
            // unprimed lets stereo mode commits avoid clearing unused buffers.
            s.primed = s.definition.id != 0 || s.primed;
            s.ism.process (s.input.data(), s.specL.data(), s.specR.data(), s.diffuseL.data(),
                           s.diffuseR.data(), s.lastL.data(), s.lastR.data(), m,
                           s.earlyL.data(), s.earlyR.data(), false);
            s.smear.process (s.diffuseL.data(), s.diffuseR.data(), m, s.scatteredEnergy > 1.e-10f ? 1.f : 0.f);
            for (int i = 0; i < m; ++i)
            {
                s.injectSm += smooth_ * (inject - s.injectSm);
                s.input[size_t (i)] += s.injectSm * .5f * (s.specL[size_t (i)] + s.specR[size_t (i)]
                    + s.diffuseL[size_t (i)] + s.diffuseR[size_t (i)] + s.lastL[size_t (i)] + s.lastR[size_t (i)]);
                erL[pos+i] += s.earlyL[size_t (i)]; erR[pos+i] += s.earlyR[size_t (i)];
            }
            sends[size_t (ordinal)] = { s.input.data(),
                s.definition.id != 0 ? &s.conditioner : nullptr, s.steering.data() };
        }
        tank_.processSources (sends.data(), kMaxSources, lateL + pos, lateR + pos, m, false);
        adoptionHold_ = std::max (0, adoptionHold_ - m); pos += m;
    }
}
std::size_t MultiSourceRoom::estimatedAllocatedBytes() const noexcept
{
    const std::size_t delaySamples = size_t (nextPowerOfTwo (int (std::ceil (1.80 * sampleRate_)) + 8));
    const std::size_t ismDynamic = 2 * delaySamples * sizeof (float)
        + 4 * sizeof (IsmBuildResult) + 4 * IsmBuildResult::kMaxTaps * 32 * 6;
    std::size_t bytes = sizeof (*this) + tank_.allocatedTankBytes() - 2 * sizeof (FdnReverb);
    for (const auto& s : sources_) if (s)
        bytes += sizeof (SourceRuntime) + ismDynamic + tank_.allocatedSourceBytes (s->conditioner)
                 - sizeof (ComplexFdn::SourceState);
    return bytes;
}
double MultiSourceRoom::debugSourceBankStamp (uint32_t id) const noexcept
{
    for (const auto& source : sources_)
        if (source && source->definition.id == id) return source->ism.debugHeardBankStamp();
    return 0;
}
} // namespace fr
