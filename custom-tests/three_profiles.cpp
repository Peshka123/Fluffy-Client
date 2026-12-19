#include <game/client/components/bestclient/inputs.h>
#include <engine/shared/config.h>
#include <cassert>
#include <cstdio>
using namespace BcInputs;
CConfig g_Config{};
static bool Near(float A,float B) { return std::abs(A-B)<.00001f; }
int main()
{
    g_Config.m_BcHeavyAmount=220;g_Config.m_BcHeavyLatency=13;
    g_Config.m_BcLightAmount=88;g_Config.m_BcLightLatency=13;
    g_Config.m_BcResponsiveAmount=220;g_Config.m_BcResponsiveLatency=13;
    g_Config.m_BcHeavySmoothing=0;g_Config.m_BcLightSmoothing=-1;g_Config.m_BcResponsiveSmoothing=-1;
    g_Config.m_FcAvaliLead=18;
    g_Config.m_FcNovaLead=30;
    for(int Mode : {9,10,11})
    {
        g_Config.m_BcInputs=Mode;
        assert(Near(EffectiveOffsetTicks(),Mode==9 ? .9f : Mode==10 ? 1.5f : 2.486f));
        assert(PredictionTicks(EffectiveOffsetTicks())==(Mode==9?1:Mode==10?2:3));
        for(float Phase : {0.f,.25f,.51f,.75f,.99f})
        {
            int Tick=100; float Intra=Phase; float Offset=EffectiveOffsetTicks();
            ApplyOffset(Offset,Tick,Intra);
            assert(Near((Tick-100)+Intra,Phase+Offset));
            assert(Tick<=100+PredictionTicks(Offset));
        }
    }
    for(int Smooth : {0,20,50,100}) for(int Curve : {1,2,3})
    {
        g_Config.m_BcInputs=2;g_Config.m_BcBestInputAmount=220;
        g_Config.m_BcBestInputLatencyComp=13;g_Config.m_BcBestInputSmoothing=Smooth;
        g_Config.m_BcBestInputInterpolation=Curve;
        float Original=EffectiveOffsetTicks();
        g_Config.m_BcInputs=11;
        assert(Near(EffectiveOffsetTicks(),Original));
        g_Config.m_BcResponsiveInterpolation=-1;
        assert(ProfileInterpolation()==Curve);
        for(float Phase : {0.f,.25f,.5f,.99f,1.f})
            assert(Near(ProfileInterpolationAmount(Phase,500,Curve),BestInterpolationAmount(Phase,500,true)));
    }
    assert(Near(InterpolationAmount(.25f,500,1),.25f));
    assert(Near(InterpolationAmount(.25f,500,2),.15625f));
    assert(Near(InterpolationAmount(.25f,500,3),.203125f));
    g_Config.m_BcInputs = BC_INPUTS_BALANCED;
    g_Config.m_FcSafiTravel = 26;
    g_Config.m_FcSafiHook = 14;
    assert(Near(EffectiveOffsetTicks(), 1.3f));
    g_Config.m_FcSafiHook = 28;
    assert(Near(EffectiveOffsetTicks(), 1.4f));
    g_Config.m_BcInputs = BC_INPUTS_SWIFT;
    g_Config.m_FcCaligoWindow = 24;
    assert(Near(EffectiveOffsetTicks(), 1.2f));

    CInputPositionCorrection Correction;
    Correction.Reconcile(vec2(0,0), vec2(0,0), 0, 46);
    assert(Correction.OffsetAt(0) == vec2(0,0)); // fresh input alone adds no tail
    Correction.Reconcile(vec2(0,0), vec2(2,0), 0, 46);
    assert(Near(Correction.OffsetAt(.023).x, -1.f));
    assert(Correction.OffsetAt(.046) == vec2(0,0));
    Correction.Reconcile(vec2(5,0), vec2(100,0), .05, 46);
    assert(Correction.OffsetAt(.05) == vec2(0,0));

    for(int Mode : {BC_INPUTS_SWIFT, BC_INPUTS_HEAVY, BC_INPUTS_LIGHT, BC_INPUTS_RESPONSIVE})
    {
        g_Config.m_BcInputs = Mode;
        g_Config.m_FcInputAdPreview = 0;
        assert(!PositionPreviewMode());
        g_Config.m_FcInputAdPreview = 1;
        assert(PositionPreviewMode() == (Mode == BC_INPUTS_RESPONSIVE));
    }
    g_Config.m_BcInputs = BC_INPUTS_RESPONSIVE;
    g_Config.m_BcResponsiveInterpolation = 2;
    assert(Near(BestInterpolationAmount(.25f,500,true), .15625f));

    CCustomMotionState Motion;
    assert(Motion.Step(BC_INPUTS_LIGHT, 0, vec2(9,0), 6) == vec2(0,0));
    const vec2 Forward = Motion.Step(BC_INPUTS_LIGHT, .004, vec2(9,0), 6);
    assert(Forward.x > 0 && Forward.x <= 2.881f);
    const vec2 Reversal = Motion.Step(BC_INPUTS_LIGHT, .008, vec2(-9,0), 6);
    assert(length(Reversal - Forward) <= 2.881f);
    assert(Motion.Step(BC_INPUTS_HEAVY, .009, vec2(9,0), 16) == vec2(0,0));
    assert(Motion.Step(BC_INPUTS_HEAVY, .250, vec2(9,0), 16) == vec2(0,0));

    CSafeHorizon Heavy;
    Heavy.Update(9,100,3,3,true); assert(Heavy.Limit(9,100,2.486f)==0);
    for(int Frame=0;Frame<200;++Frame) Heavy.Update(9,100,3,3,true);
    assert(Heavy.Limit(9,100,2.486f)==0); // repeated frames cannot recover
    Heavy.Update(9,101,3,3,true);assert(Near(Heavy.Limit(9,101,2.486f),2.486f));
    Heavy.Update(9,102,1,3,true);assert(Heavy.Limit(9,102,2.486f)==1);
    Heavy.Update(9,102,3,3,true);assert(Heavy.Limit(9,102,2.486f)==1);
    Heavy.Update(9,103,3,3,true);assert(Heavy.Limit(9,103,2.486f)==1);
    Heavy.Update(9,104,3,3,true);assert(Near(Heavy.Limit(9,104,2.486f),2.486f));
    assert(Heavy.Limit(9,105,2.486f)==0); // stale rebuild is never rendered
    assert(Heavy.Limit(11,104,2.486f)==0);
    Heavy.Invalidate();assert(Heavy.Limit(9,104,2.486f)==0);
    Heavy.Update(9,104,3,3,true);assert(Near(Heavy.Limit(9,104,2.486f),2.486f));
    CSafeHorizon Responsive;
    Responsive.Update(11,100,1,3,false);assert(Responsive.Limit(11,100,2.486f)==1);
    Responsive.Update(11,100,3,3,false);assert(Near(Responsive.Limit(11,100,2.486f),2.486f));
    auto Clear=[](vec2){return false;};
    assert(SafeInputPath(vec2(0,0),vec2(60,0),Clear,Clear));
    assert(!SafeInputPath(vec2(0,0),vec2(200,0),Clear,Clear));
    // Both endpoints are free. A wall/freeze/teleport along the swept path is not.
    auto Wall=[](vec2 P){return P.x>=25 && P.x<=30;};
    assert(!SafeInputPath(vec2(0,0),vec2(60,0),Wall,Clear));
    assert(!SafeInputPath(vec2(0,0),vec2(60,0),Clear,Wall));
    // Box corners touch a sensitive tile while the center remains clear.
    auto Corner=[](vec2 P){return P.x>20 && P.x<30 && P.y>10;};
    assert(!SafeInputPath(vec2(0,0),vec2(40,0),Clear,Corner));
    CBoundedSettings Settings{100,0,0,1000,35,0,100};
    CBoundedState State;State.Configure(9);
    State.Rebase(true,vec2(0,0),vec2(1,0),vec2(0,0),vec2(5,0),0,Settings);
    assert(State.m_Correction==vec2(0,0)); // fresh trajectory is immediate
    State.Rebase(true,vec2(0,0),vec2(1,0),vec2(1,0),vec2(2,0),.01,Settings);
    assert(State.m_Correction.x==-1);
    State.Render(vec2(1,0),vec2(2,0),.045,Settings);
    assert(Near(State.m_Correction.x,-std::exp(-1.f)));
    State.Rebase(true,vec2(0,0),vec2(1,0),vec2(200,0),vec2(201,0),.05,Settings);
    assert(State.m_Correction==vec2(0,0));
    puts("PASS: Best-compatible formulas/curves, tick phases, per-rebuild safe horizons, heavy recovery, swept walls/hazards/corners, immediate fresh input, correction decay and teleport reset.");
}
