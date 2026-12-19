#include <game/client/components/bestclient/inputs.h>
#include <engine/shared/config.h>
#include <cassert>
#include <cmath>
#include <cstdio>
CConfig g_Config{};
int main()
{
    for(int Ms : {0,10,20})
        for(float Phase : {0.f,.25f,.49f,.5f,.75f,.99f})
        {
            int Tick=100;float Intra=Phase;
            const float Offset=Ms/20.f;
            g_Config.m_BcInputs=7;
            g_Config.m_TcFastInputAmount=Ms ? Ms : 20;
            g_Config.m_BcSwiftCompensation=Ms ? 100 : 0;
            assert(std::abs(BcInputs::EffectiveOffsetTicks()-Offset)<.00001f);
            BcInputs::ApplyOffset(Offset,Tick,Intra);
            assert(std::abs((Tick-100)+Intra-(Phase+Offset))<.00001f);
            assert(Tick<=100+BcInputs::PredictionTicks(Offset));
            if(Ms==20) {assert(Tick==101);assert(std::abs(Intra-Phase)<.00001f);}
            if(Ms==10 && Phase==.25f) {assert(Tick==100);assert(Intra==.75f);}
            if(Ms==10 && Phase==.75f) {assert(Tick==101);assert(Intra==.25f);}
        }
    puts("PASS: actual production ApplyOffset/PredictionTicks match document at 0/10/20 ms and six intra-tick phases.");
}
