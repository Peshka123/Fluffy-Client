#include <game/client/components/bestclient/atlas_transition.h>
#include <game/client/components/bestclient/inputs.h>
#include <engine/shared/config.h>
#include <cassert>
#include <cmath>
#include <cstdio>
CConfig g_Config{};
int main()
{
    for(int Fps : {60,144,240,1000})
    {
        FluffyAtlas::CTransition S;S.Select(9);
        int Frames=0;while(!S.ContentVisible() && Frames<2*Fps){S.Advance(1.f/Fps,true);++Frames;}
        const float Duration=Frames/(float)Fps;
        assert(Duration>=.18f && Duration<=.22f);
        S.Return();for(int i=0;i<Fps;++i)S.Advance(1.f/Fps,true);
        assert(S.m_Progress==0.f && !S.m_Open);
    }
    // Return reverses expansion at every phase; switching keeps Arcana expanded.
    for(int Phase=0;Phase<=200;++Phase)
    {
        FluffyAtlas::CTransition S;S.Select(9);S.m_Progress=Phase/200.f;
        S.Return();for(int i=0;i<60;++i)S.Advance(.005f,true);
        assert(S.m_Progress==0 && !S.ContentVisible());
        S.Select(3);for(int i=0;i<60;++i)S.Advance(.005f,true);
        assert(S.ContentVisible() && S.m_Selected==3);
        S.Select(5);S.Advance(Phase/1000.f,true);S.Return();
        for(int i=0;i<120;++i)S.Advance(.005f,true);
        assert(S.m_Progress==0.f && !S.m_Open);
    }
    for(int Seal=0;Seal<14;++Seal)
    {
        FluffyAtlas::CTransition S;S.Select(Seal);S.Advance(0.f,false);
        assert(S.ContentVisible() && S.m_Selected==Seal);
        S.Select((Seal+1)%14);S.Advance(0.f,false);
        assert(S.ContentVisible() && S.m_Selected==(Seal+1)%14);
        S.Return();S.Advance(0.f,false);assert(S.m_Progress==0.f);
    }
    for(int From=0;From<14;++From) for(int To=0;To<14;++To)
    {
        FluffyAtlas::CTransition S;S.Select(From);S.Advance(0.f,false);
        S.Select(To);
        assert(S.m_Progress==1.f && S.ContentVisible() && S.m_Selected==To);
        S.Advance(.016f,true);assert(S.m_Progress==1.f);
    }
    g_Config.m_BcInputs=BC_INPUTS_SWIFT;g_Config.m_BcSwiftCompensation=100;
    for(int Ms : {8,12,20,24,30,36})
    {
        g_Config.m_FcCaligoWindow=Ms;
        const float Expected=std::min(Ms/20.f,3.f);
        assert(std::abs(BcInputs::EffectiveOffsetTicks()-Expected)<.00001f);
        assert(BcInputs::PredictionTicks(Expected)<=3);
        for(float Phase : {0.f,.25f,.51f,.75f,.99f})
        {
            int Tick=100;float Intra=Phase;BcInputs::ApplyOffset(Expected,Tick,Intra);
            assert(Tick<=100+BcInputs::PredictionTicks(Expected));
            assert(std::abs((Tick-100)+Intra-Expected-Phase)<.00001f);
        }
    }
    for(float Radius : {0.f,.25f,1.f,4.f}) for(int i=-1000;i<=1000;++i)
    {
        vec2 Shared(i*21.f,i*3.f);
        assert(BcInputs::CenteredInnovation(Shared,Shared,Radius)==vec2(0,0));
        vec2 D=BcInputs::CenteredInnovation(Shared+vec2(i*.1f,-i*.04f),Shared,Radius);
        assert(length(D)<=Radius+.00001f);
        if(i>0 && Radius>0) assert(D.x>0 && D.y<0);
    }
    g_Config.m_FcInputInnovationRadius=100;
    for(int Mode : {7,8,9,10,11}) {
        g_Config.m_BcInputs=Mode;g_Config.m_BcSwiftMaxOffset=g_Config.m_BcBalancedMaxOffset=g_Config.m_BcHeavyMaxOffset=g_Config.m_BcLightMaxOffset=g_Config.m_BcResponsiveMaxOffset=1066;
        assert(!BcInputs::PositionPreviewMode());
    }
    puts("PASS: 180-220 ms transitions, Return at 201 phases, 196 section switches without collapsing Arcana, all 14 seals without animation, Caligo prediction windows, centered steady trajectories and small innovation bounds.");
}
