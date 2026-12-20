// Run with the Rust movement library. Compare against original DDNet arithmetic.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <cmath>
struct CFluffyJump { int flags, total; float speed; int event; };
extern "C" CFluffyJump fluffy_jump(int,int,int,int,int,float,float,float);

struct CFluffyVelocity { float x, y; };
extern "C" CFluffyVelocity fluffy_wall_drag(float,float,float,float,int,float);
extern "C" float fluffy_move_x(float, int, float, float, float);
extern "C" CFluffyVelocity fluffy_hook_drag(float, float, float, float, float, float, int);

static float Original(float V, float Delta, float Limit)
{
    if(Delta < 0)
    {
        if(V < -Limit) return V;
        V += Delta;
        if(V < -Limit) V = -Limit;
    }
    else
    {
        if(V > Limit) return V;
        V += Delta;
        if(V > Limit) V = Limit;
    }
    return V;
}

static bool Same(float A, float B) { return std::memcmp(&A, &B, sizeof(float)) == 0; }

int main()
{
    std::mt19937 Gen(20261220);
    auto Sample = [&]() { return (int(Gen() % 200001) - 100000) / 1000.f; };
    for(int I = 0; I < 1000000; ++I)
    {
        float X = Sample(), Y = Sample(), Dx = Sample()/100.f, Dy = Sample()/100.f;
        float Limit = Gen()%401 / 10.f, Accel = Gen()%1001 / 100.f, Friction = Gen()%101 / 100.f;
        int D = I%3 - 1;
        float Ref = D ? Original(X, D*Accel, Limit) : X*Friction;
        if(!Same(Ref, fluffy_move_x(X, D, Limit, Accel, Friction))) return 1;
        float Hx = Dx*Accel, Hy = Dy*Accel;
        auto Wall = fluffy_wall_drag(X,Y,Hx,Hy,D,Limit);
        if(Hy>0) Hy*=0.3f;
        Hx *= ((Hx<0 && D<0) || (Hx>0 && D>0)) ? 0.95f : 0.75f;
        float Nx=X+Hx, Ny=Y+Hy, Speed=std::sqrt(Nx*Nx+Ny*Ny);
        bool Apply = Speed<Limit || Speed<std::sqrt(X*X+Y*Y);
        if(!Same(Wall.x,Apply?Nx:X) || !Same(Wall.y,Apply?Ny:Y)) return 3;
        for(int Target : {0, 1})
        {
            auto V = fluffy_hook_drag(X,Y,Dx,Dy,Accel,Limit,Target);
            float Ax = Target ? Accel*Dx*1.5f : -Accel*Dx*0.25f;
            float Ay = Target ? Accel*Dy*1.5f : -Accel*Dy*0.25f;
            if(!Same(V.x,Original(X,Ax,Limit)) || !Same(V.y,Original(Y,Ay,Limit))) return 2;
        }
    }
    for(int Flags=0;Flags<4;++Flags)
    for(int Jumps=-1;Jumps<=10;++Jumps)
    for(int Ground=0;Ground<2;++Ground)
    for(int Press=0;Press<2;++Press)
    {
        auto J=fluffy_jump(Flags,2,Jumps,Ground,Press,3.f,13.2f,12.f);
        int F=Flags,T=2,E=0;
        float Y=3.f;
        if(!Press) F &= ~1;
        else if(!(F&1))
        {
            if(Ground && (!(F&2) || Jumps!=0)) { E=1; F|=(Jumps>1?1:3); T=0; Y=-13.2f; }
            else if(!(F&2)) { E=2; F|=3; ++T; Y=-12.f; }
        }
        if(J.flags!=F || J.total!=T || J.event!=E || !Same(J.speed,Y)) return 4;
    }
    std::puts("PASS: 1000000 movement, 3000000 hook and 192 jump comparisons");
}
