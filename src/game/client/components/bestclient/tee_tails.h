#ifndef GAME_CLIENT_BESTCLIENT_TEE_TAILS_H
#define GAME_CLIENT_BESTCLIENT_TEE_TAILS_H
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <base/time.h>
#include <base/color.h>
#include <cmath>
#include <game/collision.h>
#include <algorithm>

namespace FluffyTails
{
struct CResponse
{
    float m_Ice=0.f, m_Bounce=0.f, m_Floor=1000.f, m_Wall=1000.f, m_Side=1.f;
    float m_Pulse=2.f, m_Velocity=0.f;
    double m_Clock=0;
    bool m_Air=false, m_Boost=false;

    void Update(float Dt,bool Reset,bool Air,bool Frozen,bool Boost,float Fall,float Floor,float Wall,float Side)
    {
        if(Reset)
        {
            *this=CResponse{};
            m_Ice=Frozen?1.f:0.f;
            m_Floor=Floor;
            m_Wall=Wall;
        }
        else
        {
            if(m_Air && !Air && !Frozen)
                m_Velocity=std::clamp(m_Velocity+std::max(0.f,Fall)*13.f,0.f,180.f);
            const float E=std::exp(-9.f*Dt), C=std::cos(21.f*Dt), S=std::sin(21.f*Dt);
            const float V=(m_Velocity+9.f*m_Bounce)/21.f;
            const float Next=E*(m_Bounce*C+V*S);
            m_Velocity=E*21.f*(V*C-m_Bounce*S)-9.f*Next;
            m_Bounce=Next;
            m_Ice=mix(m_Ice,Frozen?1.f:0.f,1.f-std::exp(-Dt*12.f));
            // Compress immediately on contact, ease out when leaving an edge.
            m_Floor=std::min(Floor,m_Floor+Dt*165.f);
            m_Wall=Side!=m_Side?Wall:std::min(Wall,m_Wall+Dt*225.f);
        }
        if(Boost && !m_Boost)m_Pulse=-.2f;
        m_Pulse=std::min(2.f,m_Pulse+Dt*3.f);
        m_Side=Side;m_Air=Air;m_Boost=Boost;
        if(!Frozen)m_Clock+=Dt;
    }
    // Bend the centreline before building the ribbon. This keeps both edges
    // and the feather fan separated when the tee is resting on a block.
    vec2 RestCurve(vec2 Free,vec2 Root,float Back,float Scale,float T,int Shape,vec2 Lag,float Wave) const
    {
        const float Contact=std::clamp((38.f*Scale-m_Floor)/std::max(1.f,23.f*Scale),0.f,1.f);
        if(Contact==0.f)return Free;
        // A broad arc with a tangent that stays continuous through the tip.
        // Never fold the wide middle of the ribbon back over itself.
        const float Reach=Shape==3?77.f:Shape==2?58.f:48.f;
        const float Curl=Shape==1?.28f:.235f;
        const float X=Reach*T*(1.f-Curl*T*T*T);
        const float Y=Shape==3 ? -12.f*T*(2.f-T)-7.f*T*T*T :
            -9.f*T-12.f*T*T*T;
        const float Flex=Wave*.34f+Lag.y*.19f;
        const vec2 Rest=Root+vec2(Back*X+Lag.x*T*.20f,Y+Flex*T*T)*Scale;
        return mix(Free,Rest,Contact*Contact*(3.f-2.f*Contact));
    }
    float m_Projection=1.f;
    vec2 Fit(vec2 P,vec2 Origin) const
    {
        auto Compress=[](float X,float Limit){
            const float D=std::max(0.f,X-Limit+8.f);
            return X-D+8.f*D/(8.f+D);
        };
        const float X=(P.x-Origin.x)*m_Side;
        const float Bent=std::min(7.f,std::max(0.f,X-m_Wall)*.22f);
        return Origin+vec2(m_Side*Compress(X*m_Projection,m_Wall),Compress(P.y-Origin.y-Bent,m_Floor));
    }
};
struct CMotion
{
    CResponse m_Map;
    float m_Fall=0.f;
    bool m_Valid=false;
    int m_Client=-1;
    uint64_t m_Identity=0;
    vec2 m_Position{},m_Lag{};
    float m_Facing=1.f;
    double m_Last=0,m_HeartUntil=0;
    int m_Hearts=0,m_Resets=0;
    void Reset(){m_Valid=false;m_HeartUntil=0;m_Lag=vec2(0,0);}
    void Heart(double Now,float Distance,bool Other)
    {
        if(Other && Distance<=240.f){m_HeartUntil=Now+2.4;++m_Hearts;}
    }
    void Step(vec2 Pos,float Facing,int Id,uint64_t Identity,double Now)
    {
        const float Dt=std::clamp(float(Now-m_Last),0.f,.05f);
        if(!m_Valid || Id!=m_Client || Identity!=m_Identity || distance(Pos,m_Position)>96.f || Now-m_Last>.2)
        {m_Lag=vec2(0,0);m_Facing=Facing;m_HeartUntil=0;++m_Resets;}
        else
        {
            const vec2 Delta=Pos-m_Position;
            // Only bend the silhouette. Never interpolate the attachment point.
            const vec2 Desired=Dt>.0001f?Delta*(-.045f/Dt):vec2(0,0);
            m_Lag=mix(m_Lag,vec2(std::clamp(Desired.x,-13.f,13.f),std::clamp(Desired.y,-10.f,10.f)),1.f-std::exp(-Dt*9.f));
            m_Facing=mix(m_Facing,Facing,1.f-std::exp(-Dt*13.f));
        }
        m_Position=Pos;m_Last=Now;m_Client=Id;m_Identity=Identity;m_Valid=true;
    }
};
inline CMotion &Motion(){static CMotion M;return M;}
inline double Seconds(){return time_get()/(double)time_freq();}
inline ColorRGBA Color(float T,float Alpha,const CResponse &Map)
{
    const ColorRGBA A=color_cast<ColorRGBA>(ColorHSLA(g_Config.m_FcTailBase,false));
    const ColorRGBA B=color_cast<ColorRGBA>(ColorHSLA(g_Config.m_FcTailMiddle,false));
    const ColorRGBA C=color_cast<ColorRGBA>(ColorHSLA(g_Config.m_FcTailTip,false));
    const float K=std::clamp(T<.5f?T*2:(T-.5f)*2,0.f,1.f);
    const auto L=T<.5f?A:B,R=T<.5f?B:C;
    const float U=K*K*(3.f-2.f*K);
    const float Flash=std::max(0.f,1.f-std::abs(T-Map.m_Pulse)*5.f);
    const float Ice=Map.m_Ice*(.58f+.25f*T);
    return ColorRGBA(mix(mix(L.r,R.r,U),.63f,Ice)+.46f*Flash,
        mix(mix(L.g,R.g,U),.89f,Ice)+.35f*Flash,mix(mix(L.b,R.b,U),1.f,Ice)+.19f*Flash,Alpha);
}
// A travelling bend, with a slower secondary movement at the tip.
inline float TailWave(int Shape, float T, float Wag, double Time)
{
    const float Speed=Shape==1?3.35f:Shape==2?2.45f:2.85f;
    const float Phase=float(std::fmod(Time*Speed, 2.0*3.14159265359));
    const float Drift=float(std::fmod(Time*1.65, 2.0*3.14159265359));
    const float Beat=float(std::fmod(Time*16.0, 2.0*3.14159265359));
    return (Shape==2?5.f:4.5f)*std::sin(Phase-T*(Shape==1?3.8f:2.65f)) +
        1.65f*T*std::sin(Drift-4.f*T) + Wag*8.f*std::sin(Beat-T*2.f);
}
inline void DrawLargeLocks(IGraphics *pG,vec2 Position,float Facing,float Scale,float Alpha,int Shape,vec2 Lag,float Wag,double Time,const CResponse &Map)
{
    auto Fit=[&](vec2 P){return Map.Fit(P,Position);};
    const float Back=-Facing;
    const vec2 Root=Position+vec2(Back*8.f,6.f)*Scale;
    auto Spine=[&](float T){
        const float Wave=TailWave(Shape,T,Wag,Time);
        const vec2 Free=Root+vec2(Back*((Shape==2?63.f:77.f)*T-12.f*T*T)+Lag.x*T*T,
            (Shape==2?14.f:17.f)*T*T+std::sin(T*3.14159265f)*3.f+Lag.y*T*T+Wave*T*(.35f+.65f*T))*Scale;
        return Map.RestCurve(Free,Root,Back,Scale,T,Shape,Lag,Wave);
    };
    auto Normal=[&](float T){vec2 D=Spine(std::min(1.f,T+.006f))-Spine(std::max(0.f,T-.006f));return normalize(vec2(-D.y,D.x));};
    // Broad silhouette lobes, not individual hairs. Each notch forms a large lock.
    const vec2 Upper[]={{0,3.5f},{.16f,9},{.31f,18},{.42f,12},{.58f,19},{.69f,11},{.84f,14},{1,0}};
    const vec2 Lower[]={{0,3.5f},{.20f,11},{.40f,18},{.51f,12},{.68f,18},{.78f,10},{.90f,10},{1,0}};
    auto Profile=[&](float T,const vec2 *pKnots,int Count){
        for(int I=1;I<Count;++I)if(T<=pKnots[I].x){float U=(T-pKnots[I-1].x)/(pKnots[I].x-pKnots[I-1].x);return mix(pKnots[I-1].y,pKnots[I].y,U*U*(3-2*U));}
        return 0.f;
    };
    pG->TextureClear();pG->QuadsBegin();pG->QuadsSetRotation(0);
    // Avali has one long flexible stem and a row of broad overlapping feathers.
    // The terminal three feathers are longer, as in the supplied reference.
    if(Shape==3)
    {
        for(int I=0;I<9;++I)
        {
            const float T=.055f+I*.045f;
            vec2 Axis=normalize(Spine(T+.01f)-Spine(T-.01f));
            vec2 Out=Normal(T);if(Out.y<0)Out=-Out;
            const vec2 Start=Spine(T),Control=Start+Out*(12.f*Scale)+Axis*(3.f*Scale);
            const vec2 End=Start+Out*((17.f-I*.65f)*Scale)+Axis*((11.f+1.6f*std::sin(float(std::fmod(Time*4.,6.28318530718))-I*.48f))*Scale);
            auto Feather=[&](float U){return Start*((1-U)*(1-U))+Control*(2*U*(1-U))+End*(U*U);};
            for(int Pass=0;Pass<2;++Pass)for(int J=0;J<18;++J)
            {
                const float U=J/18.f,V=(J+1)/18.f;
                auto Width=[&](float X){return (5.f*std::pow(std::max(0.f,std::sin(X*3.14159265f)),.75f)+(Pass==0?.7f:0.f)*(1-X))*Scale;};
                auto C=Color(std::clamp(T+U*.32f,0.f,1.f),Alpha,Map);
                if(Pass==0){C.r*=.3f;C.g*=.3f;C.b*=.3f;}pG->SetColor(C);
                IGraphics::CFreeformItem Q(Fit(Feather(U)-Axis*Width(U)),Fit(Feather(V)-Axis*Width(V)),Fit(Feather(U)+Axis*Width(U)),Fit(Feather(V)+Axis*Width(V)));pG->QuadsDrawFreeform(&Q,1);
            }
        }
    }
    for(int Pass=0;Pass<2;++Pass)for(int I=0;I<80;++I)
    {
        float A=I/80.f,B=(I+1)/80.f;
        auto Width=[&](float T,bool Top){
            if(Shape==2)return Profile(T,Top?Upper:Lower,8)*Scale;
            // Thin stem becoming three large feather tips at the end.
            const vec2 Tip[]={{0,3},{.53f,2.4f},{.65f,3.5f},{.77f,8},{.81f,5},{.89f,8},{.92f,4},{1,0}};
            return Profile(T,Tip,8)*Scale;
        };
        const float OutlineA=Pass==0?.75f*Scale*(1-A):0.f,OutlineB=Pass==0?.75f*Scale*(1-B):0.f;
        vec2 P=Spine(A),Q=Spine(B),N=Normal(A),M=Normal(B);
        auto C=Color((A+B)*.5f,Alpha,Map);if(Pass==0){C.r*=.3f;C.g*=.3f;C.b*=.3f;}pG->SetColor(C);
        IGraphics::CFreeformItem Quad(Fit(P-N*(Width(A,true)+OutlineA)),Fit(Q-M*(Width(B,true)+OutlineB)),Fit(P+N*(Width(A,false)+OutlineA)),Fit(Q+M*(Width(B,false)+OutlineB)));pG->QuadsDrawFreeform(&Quad,1);
    }
    pG->QuadsEnd();pG->SetColor(1,1,1,1);
}
inline void Draw(IGraphics *pG,vec2 Position,float Facing,float Scale,float Alpha,int Shape,vec2 Lag,float Wag,double Time,const CResponse &Map=CResponse{})
{
    if(Shape<1 || Shape>3 || Alpha<=0)return;
    if(Shape==3){DrawLargeLocks(pG,Position,Facing,Scale,Alpha,Shape,Lag,Wag,Time,Map);return;}
    auto Fit=[&](vec2 P){return Map.Fit(P,Position);};
    const float Back=-Facing;
    const vec2 Root=Position+vec2(Back*8.f,6.f)*Scale;
    pG->TextureClear();pG->QuadsBegin();pG->QuadsSetRotation(0);
    const int Feathers=Shape==3?7:1;
    for(int F=0;F<Feathers;++F)
    {
        const float FeatherIndex=F-(Feathers-1)*.5f;
        const float Fan=Shape==3?FeatherIndex*.07f:0.f;
        auto Center=[&](float T){
            const float L=Shape==1?48.f:(Shape==2?57.f:64.f-std::abs(FeatherIndex)*3.5f);
            // A travelling wave bends the entire tail, with a quiet base and loose tip.
            const float Sway=TailWave(Shape,T,Wag,Time);
            const float X=Back*(L*T-12.f*T*T)+Lag.x*T*.75f;
            const float Y=(Shape==3?20.f:14.f)*T*T+std::sin(T*3.14159265f)*3.f+Lag.y*T*T+Sway*T*(.35f+.65f*T)+Fan*L*T*T;
            return Map.RestCurve(Root+vec2(X,Y)*Scale,Root,Back,Scale,T,Shape,Lag,Sway);
        };
        auto Width=[&](float T){
            if(Shape==1)return (4.8f*(1.f-.58f*T))*Scale;
            if(Shape==2)return (3.f*(1-T)+11.5f*std::pow(std::max(0.f,std::sin(T*3.14159265f)),.9f))*Scale;
            return (1.4f*(1-T)+4.8f*std::max(0.f,std::sin(T*3.14159265f)))*Scale;
        };
        // Curved overlapping wisps follow the same bent spine as the silhouette.
        // Their translucent tapered tips soften the edge without a sawtooth outline.
        const int Wisps=Shape==2?0:(Shape==1?16:12);
        for(int Side : {-1,1})for(int I=0;I<Wisps;++I)
        {
            const float T=.09f+.82f*(I+.35f*(Side>0))/(float)Wisps;
            const vec2 Tangent=normalize(Center(T+.008f)-Center(T-.008f));
            const vec2 Normal=vec2(-Tangent.y,Tangent.x)*(float)Side;
            const float Fur=(Shape==2?4.6f:Shape==1?2.3f:1.9f)*(1.f+.18f*std::sin(I*2.7f+F))*Scale;
            const vec2 Start=Center(T)+Normal*Width(T)*.82f;
            const vec2 Control=Start+Normal*Fur+Tangent*Fur*.25f;
            const vec2 End=Start+Normal*Fur*.85f+Tangent*Fur*1.35f;
            auto Hair=[&](float U){return Start*((1-U)*(1-U))+Control*(2*U*(1-U))+End*(U*U);};
            for(int J=0;J<6;++J)
            {
                const float U=J/6.f,V=(J+1)/6.f;
                const float W0=(1-U)*(.65f+.45f*std::sin(U*3.14159265f))*Scale;
                const float W1=(1-V)*(.65f+.45f*std::sin(V*3.14159265f))*Scale;
                auto C=Color(T,Alpha*(.72f-.24f*U),Map);pG->SetColor(C);
                IGraphics::CFreeformItem Q(Fit(Hair(U)-Tangent*W0),Fit(Hair(V)-Tangent*W1),Fit(Hair(U)+Tangent*W0),Fit(Hair(V)+Tangent*W1));
                pG->QuadsDrawFreeform(&Q,1);
            }
        }
        for(int I=0;I<40;++I)
        {
            float A=I/40.f,B=(I+1)/40.f;
            auto Normal=[&](float T){vec2 D=Center(std::min(1.f,T+.006f))-Center(std::max(0.f,T-.006f));return normalize(vec2(-D.y,D.x));};
            vec2 P=Center(A),Q=Center(B),N=Normal(A)*Width(A),M=Normal(B)*Width(B);
            const ColorRGBA C=Color((A+B)*.5f,Alpha,Map);pG->SetColor(C);
            // Shade the lower edge and catch light along the upper curve.
            if(Back<0){N=-N;M=-M;}
            auto Band=[&](float From,float To,ColorRGBA Tint){
                pG->SetColor(Tint);
                IGraphics::CFreeformItem Quad(Fit(P+N*From),Fit(Q+M*From),Fit(P+N*To),Fit(Q+M*To));
                pG->QuadsDrawFreeform(&Quad,1);
            };
            Band(-1.f,-.76f,ColorRGBA(C.r*.79f+.21f,C.g*.79f+.21f,C.b*.79f+.21f,C.a));
            Band(-.76f,.58f,C);
            Band(.58f,1.f,ColorRGBA(C.r*.69f,C.g*.69f,C.b*.76f,C.a));
        }
        if(Shape==1){const auto C=Color(1.f,Alpha,Map);pG->SetColor(C);vec2 Tip=Fit(Center(1));pG->DrawCircle(Tip.x,Tip.y,Width(1),16);}
    }
    pG->QuadsEnd();pG->SetColor(1,1,1,1);
}
inline void Render(IGraphics *pG,vec2 Pos,float Facing,int Id,uint64_t Identity,float Size,float Alpha,
    const CCollision *pCollision,vec2 Physical,vec2 Vel,bool Air,bool Frozen)
{
    auto &M=Motion();
    if(!g_Config.m_FcTailShape || g_Config.m_FcHexxedxx){M.Reset();return;}
    const double Now=Seconds();
    const float Dt=std::clamp(float(Now-M.m_Last),0.f,.1f);
    const int Resets=M.m_Resets;
    M.Step(Pos,Facing,Id,Identity,Now);
    const float Side=M.m_Facing>0?-1.f:1.f;
    const float Scale=Size/64.f;
    float Floor=64.f*Scale,Wall=96.f*Scale;
    for(float D=8.f;D<Wall;D+=3.f)
        if(pCollision->CheckPoint(Pos+vec2(Side*D,4.f)))
            Wall=D-2.f;
    for(float D=8.f;D<Floor;D+=3.f)
        if(pCollision->CheckPoint(Pos+vec2(Side*std::min(21.f*Scale,Wall*.7f),D)) ||
            pCollision->CheckPoint(Pos+vec2(Side*std::min(42.f*Scale,Wall*.85f),D)))
            Floor=D-2.f;
    // A foot can still be on the last pixel of a ledge when the tip
    // is already over empty space.
    if(!Air)
        Floor=std::min(Floor,15.f);
    auto &Map=M.m_Map;
    Map.Update(Dt,Resets!=M.m_Resets,Air,Frozen,pCollision->IsSpeedup(pCollision->GetPureMapIndex(Physical)),
        M.m_Fall,Floor,Wall,Side);
    M.m_Fall=Vel.y;
    const float Wag=std::clamp(float((M.m_HeartUntil-Now)/.45),0.f,1.f)*(1.f-Map.m_Ice);
    // Build the full ribbon first, then project it behind the body on turns.
    // Interpolating the spine alone used to flip normals near zero facing.
    Map.m_Projection=std::abs(M.m_Facing);
    if(Map.m_Projection<.06f)return;
    const vec2 Bend=vec2(M.m_Lag.x*Map.m_Projection,M.m_Lag.y)+vec2(0,Map.m_Bounce*(g_Config.m_FcTailShape==2?1.35f:1.f));
    Draw(pG,Pos,-Side,Scale,Alpha,g_Config.m_FcTailShape,Bend*(1.f-Map.m_Ice),Wag,Map.m_Clock,Map);
}
}
#endif
