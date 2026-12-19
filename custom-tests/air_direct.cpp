#include "game/client/components/bestclient/bounded_input.h"
#include <cassert>
#include <cstdio>
using namespace BcInputs;
int main(){
 for(float R:{0.f,.25f,1.f,2.5f,4.f})for(int i=-10000;i<=10000;++i){
  vec2 D(i*.001f,i*.0002f),B(100,300);
  vec2 V=DirectAirInnovation(B+D,B,R);
  assert(length(V)<=R+.00001f);
  if(R>0 && length(D)<R*.49f)assert(distance(V,D)<.00003f);
  assert(DirectAirInnovation(B,B,R)==vec2(0,0));
 }
 for(float R:{.25f,1.f,2.5f,4.f}){
  float K=R*.5f,E=.0001f;
  float A=DirectAirInnovation(vec2(K-E,0),vec2(0,0),R).x;
  float B=DirectAirInnovation(vec2(K+E,0),vec2(0,0),R).x;
  assert((B-A)/(2*E)>.99f && (B-A)/(2*E)<1.01f);
 }
 puts("PASS: direct air innovation preserves small physical corrections, is centered, bounded and continuous at its safety knee.");
}
