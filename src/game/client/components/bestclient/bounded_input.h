// Bounded display of physically predicted input. Network input history is unchanged.
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_BOUNDED_INPUT_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_BOUNDED_INPUT_H
#include <base/vmath.h>
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace BcInputs
{
constexpr float MAX_VISUAL_OFFSET = 10.66f;
// Innovation is the difference between two forecasts of the SAME time: fresh
// controls versus committed controls. Shared velocity/gravity never become lead.
inline vec2 CenteredInnovation(vec2 Fresh, vec2 Committed, float Radius)
{
    const vec2 Delta=Fresh-Committed;
    const float Size=length(Delta);
    if(!std::isfinite(Size) || Size<.001f || Radius<=0.f) return vec2(0,0);
    return Delta/(1.f+Size/Radius); // Smooth saturation; no permanent edge clamp.
}
// Pass small air-control corrections through exactly. Soften only near the
// safety boundary; no low-pass filter, derivative estimator or extra momentum.
inline vec2 DirectAirInnovation(vec2 Fresh,vec2 Committed,float Radius)
{
    const vec2 Delta=Fresh-Committed;
    const float Size=length(Delta);
    if(!std::isfinite(Size) || Size<.001f || Radius<=0.f) return vec2(0,0);
    const float Knee=Radius*.5f;
    if(Size<=Knee) return Delta;
    const float Excess=Size-Knee;
    return Delta*((Knee+Knee*Excess/(Excess+Knee))/Size);
}
template<typename TBoxBlocked, typename TTileSensitive>
bool SafeInputPath(vec2 From, vec2 To, TBoxBlocked BoxBlocked, TTileSensitive TileSensitive)
{
    const float Len = distance(From, To);
    if(!std::isfinite(Len) || Len > 64.f) return false;
    const int Steps = std::max(1, (int)std::ceil(Len / 4.f));
    for(int Step = 0; Step <= Steps; ++Step)
    {
        const vec2 Pos = mix(From, To, Step / (float)Steps);
        if(BoxBlocked(Pos)) return false;
        for(int X = -1; X <= 1; ++X)
            for(int Y = -1; Y <= 1; ++Y)
                if(TileSensitive(Pos + vec2(X*14.f, Y*14.f))) return false;
    }
    return true;
}
struct CBoundedSettings
{
    int m_Compensation = 100;
    int m_Smoothing = 70;
    int m_WeightMs = 0;
    int m_MaxOffset = 1000;
    int m_CorrectionMs = 16;
    int m_ResponseMs = 3;
    int m_RevisionBlend = -1;
};
inline float ProfileOffsetTicks(int Amount, int Latency, int Smoothing, float Horizon)
{
    return std::clamp(Amount / 100.f * (1.f - std::clamp(Smoothing, 0, 100) / 200.f) *
        (1.f + std::clamp(Latency, 0, 100) / 100.f), 0.f, Horizon);
}
inline float InterpolationAmount(float Fraction, float Distance, int Mode)
{
    const float T = std::clamp(Fraction, 0.f, 1.f);
    const float Cubic = T*T*(3.f-2.f*T);
    if(Mode == 2) return Cubic;
    if(Mode == 3) return mix(T, Cubic, std::clamp(Distance/1000.f, 0.f, 1.f));
    return T;
}
// Every rebuild replaces the safety decision. Recovery counts distinct regular
// ticks, never frames or repeated predictions of the same regular tick.
struct CSafeHorizon
{
    int m_Mode = -1, m_ReferenceTick = -1, m_Steps = 0;
    int m_StableTicks = 0, m_LastStableTick = -1;
    bool m_Available = false;
    void Reset() { *this = CSafeHorizon{}; }
    void Invalidate() { m_Available = false; }
    void Update(int Mode, int Tick, int SafeSteps, int RequestedSteps, bool Heavy)
    {
        if(m_Mode != Mode || Tick < m_ReferenceTick || Tick > m_ReferenceTick + 5)
        { Reset(); m_Mode = Mode; }
        m_ReferenceTick = Tick;
        m_Available = true;
        if(SafeSteps < RequestedSteps)
        {
            m_Steps = SafeSteps;
            m_StableTicks = 0; m_LastStableTick = Tick;
        }
        else
        {
            if(m_LastStableTick != Tick)
            { ++m_StableTicks; m_LastStableTick = Tick; }
            if(!Heavy || m_StableTicks >= 2) m_Steps = SafeSteps;
            else m_Steps = std::min(m_Steps, SafeSteps);
        }
    }
    float Limit(int Mode, int Tick, float Requested) const
    {
        return m_Available && m_Mode == Mode && m_ReferenceTick == Tick ? std::min(Requested, (float)m_Steps) : 0.f;
    }
};
inline float OffsetLimit(const CBoundedSettings &Settings)
{
    return std::clamp(Settings.m_MaxOffset / 100.f, 0.f, MAX_VISUAL_OFFSET);
}
inline float InputOffsetTicks(const CBoundedSettings &Settings)
{
    // Original Fast units (20 ms = one tick), with a shorter Heavy horizon.
    return std::clamp((std::clamp(Settings.m_Compensation, 0, 100) * .2f -
        std::clamp(Settings.m_WeightMs, 0, 30)) / 20.f, 0.f, 1.f);
}
template<std::size_t N>
bool SamplePrediction(const vec2 (&aPos)[N], const int (&aTick)[N], int Tick, float Intra, vec2 &Out)
{
    if(Tick <= 0 || !std::isfinite(Intra) || aTick[(Tick - 1) % N] != Tick - 1 || aTick[Tick % N] != Tick)
        return false;
    Out = mix(aPos[(Tick - 1) % N], aPos[Tick % N], Intra);
    return true;
}
inline vec2 LimitOffset(vec2 Offset, float Limit)
{
    const float Size = length(Offset);
    if(!std::isfinite(Size)) return vec2(0, 0);
    return Size > Limit && Size > 0.f ? Offset * (Limit / Size) : Offset;
}
inline vec2 BoundedPosition(vec2 Physical, vec2 Desired, const CBoundedSettings &Settings)
{
    const float Limit = OffsetLimit(Settings);
    vec2 Offset = LimitOffset(Desired - Physical, Limit);
    vec2 Result = Physical + Offset;
    for(int Retry = 0; Retry < 4 && length(Result - Physical) > Limit; ++Retry)
    {
        Offset *= .99f;
        Result = Physical + Offset;
    }
    return length(Result - Physical) <= Limit ? Result : Physical;
}
// The old and rebuilt regular positions are sampled at the same prediction time.
// Only their difference is carried into rendering. Fresh input changes the target immediately.
struct CCustomMotionState
{
    int m_Mode = -1;
    double m_LastTime = 0.0;
    vec2 m_Lead = vec2(0, 0);

    void Reset() { *this = {}; }

    vec2 Step(int Mode, double Now, vec2 Target, int ResponseMs)
    {
        const double Dt = Now - m_LastTime;
        if(m_Mode != Mode || Dt < 0.0 || Dt > .12)
        {
            m_Mode = Mode;
            m_LastTime = Now;
            m_Lead = vec2(0, 0);
            return m_Lead;
        }
        if(Dt == 0.0)
            return m_Lead;
        m_LastTime = Now;
        const float Weight = 1.f - std::exp(-(float)Dt * 3000.f / std::max(1, ResponseMs));
        m_Lead += LimitOffset((Target - m_Lead) * Weight, 720.f * (float)Dt);
        return m_Lead;
    }
};

struct CInputPositionCorrection
{
    int m_Mode = -1;
    vec2 m_Offset = vec2(0, 0);
    double m_Start = 0;
    double m_End = 0;

    void Reset() { *this = {}; }

    vec2 OffsetAt(double Now) const
    {
        if(Now >= m_End || m_End <= m_Start)
            return vec2(0, 0);
        const float Progress = std::clamp((float)((Now - m_Start) / (m_End - m_Start)), 0.f, 1.f);
        return m_Offset * (1.f - Progress * Progress * (3.f - 2.f * Progress));
    }

    void Reconcile(vec2 PreviousBase, vec2 Base, double Now, int DurationMs, float MaxCorrection = 4.f)
    {
        const vec2 Delta = PreviousBase - Base;
        const float Error = length(Delta);
        if(DurationMs <= 0 || !std::isfinite(Error) || Error > MaxCorrection)
        {
            m_Offset = vec2(0, 0);
            return;
        }
        if(Error < .001f)
            return;
        m_Offset = LimitOffset(OffsetAt(Now) + Delta, MaxCorrection);
        m_Start = Now;
        m_End = Now + DurationMs / 1000.0;
    }
};

struct CBoundedState
{
    int m_Mode = -1;
    bool m_Valid = false;
    double m_LastTime = 0;
    float m_TimeConstant = .003f;
    vec2 m_Correction = vec2(0, 0);
    vec2 m_Offset = vec2(0, 0);
    void Reset() { *this = CBoundedState{}; }
    void Configure(int Mode)
    {
        if(m_Mode != Mode) { Reset(); m_Mode = Mode; }
    }
    void Advance(double Now)
    {
        if(!std::isfinite(Now)) { Reset(); return; }
        if(m_Valid)
        {
            const double Dt = Now - m_LastTime;
            if(Dt < 0 || Dt > .25) m_Correction = vec2(0, 0);
            else m_Correction *= std::exp(-(float)Dt / m_TimeConstant);
        }
        m_LastTime = Now;
        m_Valid = true;
    }
    // Old and rebuilt trajectories sampled at exactly the SAME prediction time.
    // No velocity extrapolation, acceleration estimator, or frame-sized reversal branch.
    void Rebase(bool BeforeValid, vec2 BeforeBase, vec2 BeforeTarget, vec2 AfterBase,
        vec2 AfterTarget, double Now, const CBoundedSettings &Settings)
    {
        Advance(Now);
        if(!BeforeValid || length(AfterBase - BeforeBase) > 64.f ||
            length(AfterTarget - BeforeTarget) > 64.f)
        {
            m_Correction = vec2(0, 0);
            return;
        }
        if(Settings.m_RevisionBlend >= 0 && length(AfterTarget - BeforeTarget) > OffsetLimit(Settings))
        { m_Correction = vec2(0, 0); return; }
        const bool BaseChanged = length(AfterBase - BeforeBase) > .001f;
        const float DurationMs = BaseChanged ? (float)Settings.m_CorrectionMs :
            (float)(Settings.m_ResponseMs + Settings.m_WeightMs);
        if(DurationMs <= 0.f) { m_Correction = vec2(0, 0); return; }
        m_TimeConstant = std::clamp(DurationMs, 1.f, 100.f) / 1000.f;
        m_Correction += (BeforeTarget - AfterTarget) * std::clamp((Settings.m_RevisionBlend < 0 ? Settings.m_Smoothing : Settings.m_RevisionBlend) / 100.f, 0.f, 1.f);
        m_Correction = LimitOffset(m_Correction, 2.f * OffsetLimit(Settings));
    }
    vec2 Render(vec2 Physical, vec2 Target, double Now, const CBoundedSettings &Settings)
    {
        Advance(Now);
        vec2 Result = BoundedPosition(Physical, Target + m_Correction, Settings);
        m_Offset = Result - Physical;
        return Result;
    }
};
}
#endif
