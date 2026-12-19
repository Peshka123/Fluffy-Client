#include "game/client/components/bestclient/inputs.h"
#include <engine/shared/config.h>
#include <cassert>
#include <cstdio>
CConfig g_Config{};
int main(){
 g_Config.m_FcInputAdPreview=1;g_Config.m_FcInputAdRadius=900;
 g_Config.m_FcInputInnovationRadius=100;
 for(int Mode:{7,8,9,10,11}){
  g_Config.m_BcInputs=Mode;g_Config.m_BcSwiftMaxOffset=g_Config.m_BcBalancedMaxOffset=g_Config.m_BcHeavyMaxOffset=g_Config.m_BcLightMaxOffset=g_Config.m_BcResponsiveMaxOffset=133;
  auto S=BcInputs::BoundedSettings();assert(BcInputs::OffsetLimit(S)==9.f);
  assert(S.m_CorrectionMs==0 && S.m_ResponseMs==0);
  float Last=-1000;
  for(int i=-10000;i<=10000;++i){
   vec2 B(100,300),F=B+vec2(i*.01f,0);
   vec2 T=B+BcInputs::DirectAirInnovation(F,B,BcInputs::OffsetLimit(S));
   assert(T.y==B.y && T.x>=Last);Last=T.x;
   assert(distance(T,B)<=9.00001f);
   if(i==100)assert(distance(T,F)<.00001f);
  }
  g_Config.m_FcInputAdPreview=0;assert(BcInputs::OffsetLimit(BcInputs::BoundedSettings())==1.f);g_Config.m_FcInputAdPreview=1;
 }
 puts("PASS: five profiles, independent preview radius, direct correction settings, monotonic horizontal forecast and centered-mode fallback.");
}
