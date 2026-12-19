#include <game/client/components/bestclient/bounded_input.h>
#include <engine/client/input_history.h>
#include <cassert>
#include <cstdio>
#include <random>
using namespace BcInputs;
struct Input { int m_Tick=-1; int Direction=0; };
int main()
{
    Input History[200]; assert(InputAtOrBefore(History,10)==-1);
    for(int A=0;A<200;++A) for(int B=0;B<200;++B)
    {
        if(A==B) continue;
        for(auto &I:History) I={};
        History[A]={10,1}; History[B]={10,-1};
        assert(InputAtOrBefore(History,10)==std::min(A,B));
        History[(std::max(A,B)+1)%200]={11,0};
        const int Pick=InputAtOrBefore(History,10);
        if(Pick>=0) assert(History[Pick].m_Tick<=10);
    }
    vec2 Positions[200]={}; int Ticks[200]; std::fill(std::begin(Ticks),std::end(Ticks),-1);
    vec2 Out;
    assert(!SamplePrediction(Positions,Ticks,200,.5f,Out));
    Positions[199]=vec2(0,0); Ticks[199]=199;
    Positions[0]=vec2(2,0); Ticks[0]=200;
    assert(SamplePrediction(Positions,Ticks,200,.5f,Out) && Out==vec2(1,0));
    assert(!SamplePrediction(Positions,Ticks,400,.5f,Out)); // Ring index alone is not validity.
    assert(!SamplePrediction(Positions,Ticks,0,.5f,Out));

    const CBoundedSettings Profiles[]={{100,70,0,1000,16,3},{80,100,0,900,24,7},{70,100,6,1000,32,14}};
    assert(std::abs(InputOffsetTicks(Profiles[0])-1.f)<.00001f);
    assert(std::abs(InputOffsetTicks(Profiles[1])-.8f)<.00001f);
    assert(std::abs(InputOffsetTicks(Profiles[2])-.4f)<.00001f);
    for(auto Settings:Profiles)
    {
        for(int Fps:{60,144,240,1000})
        {
            CBoundedState State;State.Configure(7);
            // Same old/new path through changing displacement: absolutely no fake corrections.
            for(int Frame=0;Frame<2*Fps;++Frame)
            {
                double Time=double(Frame)/Fps;
                vec2 Base((float)(Time*Time*250),50);
                vec2 Target=Base+vec2((float)(Time*4),0);
                State.Rebase(true,Base,Target,Base,Target,Time,Settings);
                assert(State.m_Correction==vec2(0,0));
                vec2 Render=State.Render(Base,Target,Time,Settings);
                assert(length(Render-Base)<=OffsetLimit(Settings));
            }
            // Compare a real revision at fixed elapsed time, independent of render/update count.
            State.Reset(); State.Configure(7); Settings.m_Smoothing=100;
            State.Rebase(true,vec2(0,0),vec2(0,0),vec2(0,0),vec2(2,0),0,Settings);
            assert(State.Render(vec2(0,0),vec2(2,0),0,Settings)==vec2(0,0));
            for(int Frame=1;Frame<=Fps/100;++Frame)
                State.Render(vec2(0,0),vec2(2,0),std::min(double(Frame)/Fps,.01),Settings);
            vec2 R=State.Render(vec2(0,0),vec2(2,0),.01,Settings);
            float Expected=2.f*(1.f-std::exp(-.01f/((Settings.m_ResponseMs+Settings.m_WeightMs)/1000.f)));
            assert(std::abs(R.x-Expected)<.0001f);
            State.Configure(8); assert(State.m_Correction==vec2(0,0));
            State.Rebase(true,vec2(0,0),vec2(0,0),vec2(2000,0),vec2(2002,0),.02,Settings);
            assert(State.m_Correction==vec2(0,0));
        }
    }
    std::mt19937 Rng(104);std::uniform_real_distribution<float>D(-50000,50000);
    for(int i=0;i<100000;++i)
    {
        auto Settings=Profiles[i%3];Settings.m_MaxOffset=i%1067;
        vec2 Base(D(Rng),D(Rng)),Target(D(Rng),D(Rng));
        vec2 Render=BoundedPosition(Base,Target,Settings);
        assert(length(Render-Base)<=OffsetLimit(Settings));
        assert(length(Render-Base)<32.f/3.f);
    }
    std::puts("PASS: server-compatible tick ties (39800 arrangements), valid cached ticks, real horizons, zero false corrections, frame-independent revision decay, resets, 100000 bounded positions.");
}
