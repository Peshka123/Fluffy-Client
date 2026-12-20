// DDNet reference movement (c) Magnus Auvinen. See license.txt.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <cstdint>
struct vec2 {
    float x,y;
    vec2(float X,float Y):x(X),y(Y){}
    vec2 operator+(vec2 b) const {return {x+b.x,y+b.y};}
    vec2 operator*(float f) const {return {x*f,y*f};}
    bool operator==(vec2 b) const {return x==b.x && y==b.y;}
};
float length(vec2 v){return std::sqrt(v.x*v.x+v.y*v.y);}
unsigned char tiles[32*32*4];
bool solid(float x,float y){
    auto index=[](float v){return std::clamp(int(v>0?v+0.5f:v-0.5f)/32,0,31);};
    int tile=tiles[4*(index(y)*32+index(x))];
    return tile==1 || tile==3;
}
bool TestBox(vec2 p,vec2 size){
    for(int x:{-1,1})for(int y:{-1,1})
        if(solid(p.x+x*size.x*.5f,p.y+y*size.y*.5f))return true;
    return false;
}
void OriginalBox(vec2 *pInoutPos, vec2 *pInoutVel, vec2 Size, vec2 Elasticity, bool *pGrounded)
{
	// do the move
	vec2 Pos = *pInoutPos;
	vec2 Vel = *pInoutVel;

	float Distance = length(Vel);
	int Max = (int)Distance;

	if(Distance > 0.00001f)
	{
		float Fraction = 1.0f / (float)(Max + 1);
		float ElasticityX = std::clamp(Elasticity.x, -1.0f, 1.0f);
		float ElasticityY = std::clamp(Elasticity.y, -1.0f, 1.0f);

		for(int i = 0; i <= Max; i++)
		{
			// Early break as optimization to stop checking for collisions for
			// large distances after the obstacles we have already hit reduced
			// our speed to exactly 0.
			if(Vel == vec2(0, 0))
			{
				break;
			}

			vec2 NewPos = Pos + Vel * Fraction; // TODO: this row is not nice

			// Fraction can be very small and thus the calculation has no effect, no
			// reason to continue calculating.
			if(NewPos == Pos)
			{
				break;
			}

			if(TestBox(vec2(NewPos.x, NewPos.y), Size))
			{
				int Hits = 0;

				if(TestBox(vec2(Pos.x, NewPos.y), Size))
				{
					if(pGrounded && ElasticityY > 0 && Vel.y > 0)
						*pGrounded = true;
					NewPos.y = Pos.y;
					Vel.y *= -ElasticityY;
					Hits++;
				}

				if(TestBox(vec2(NewPos.x, Pos.y), Size))
				{
					NewPos.x = Pos.x;
					Vel.x *= -ElasticityX;
					Hits++;
				}

				// neither of the tests got a collision.
				// this is a real _corner case_!
				if(Hits == 0)
				{
					if(pGrounded && ElasticityY > 0 && Vel.y > 0)
						*pGrounded = true;
					NewPos.y = Pos.y;
					Vel.y *= -ElasticityY;
					NewPos.x = Pos.x;
					Vel.x *= -ElasticityX;
				}
			}

			Pos = NewPos;
		}
	}

	*pInoutPos = Pos;
	*pInoutVel = Vel;
}


struct Grid {const unsigned char *tiles;int w,h;unsigned char solid,nohook;};
struct Motion {float x,y,vx,vy;int grounded;};
struct Count {int presses,releases;};
struct Header {int flags,size,sequence;};
struct Tick {int index;float intra;};
struct Pair {float a,b;};
extern "C" Motion fluffy_move_box(Grid,float,float,float,float,float,float,float,float);
extern "C" Count fluffy_count_input(int,int,int);
extern "C" unsigned fluffy_pack(unsigned,unsigned,unsigned,unsigned);
extern "C" Header fluffy_unpack(unsigned char,unsigned char,unsigned char,unsigned,int);
extern "C" int fluffy_ack(int,int,int);
extern "C" Tick fluffy_tick(int64_t,int64_t,float,int,int64_t,int);
extern "C" Pair fluffy_view(float,float);
extern "C" Pair fluffy_split(float,float,float);
struct Rect { float x,y,w,h; };
struct Partition { Rect first,second; };
extern "C" Partition fluffy_partition(Rect,float,int,int);
extern "C" Rect fluffy_margin(Rect,float,float);
extern "C" int fluffy_inside(Rect,float,float);
extern "C" Motion fluffy_point(Grid,float,float,float,float,float);
extern "C" int fluffy_probe(Grid,float,float,float,float,int);
int main(){
    std::mt19937 gen(500);
    for(int i=0;i<32*32;++i)tiles[4*i]=gen()%10;
    auto sample=[&](){return float(int(gen()%8193)-4096)/32;};
    for(int i=0;i<100000;++i){
        vec2 p(sample()*5+512,sample()*5+512),v(sample(),sample()),size(28,28),e(sample()/80,sample()/80);
        if(i%5==0)v.x=0;
        if(i%7==0)v.y=0;
        bool ground=false;
        Grid grid{tiles,32,32,1,3};
        auto bounce=fluffy_point(grid,p.x,p.y,v.x,v.y,e.x);
        bool hit=solid(p.x+v.x,p.y+v.y);
        bool hx=hit&&solid(p.x+v.x,p.y),hy=hit&&solid(p.x,p.y+v.y);
        if(bounce.grounded!=hx+hy || bounce.x!=(hit?p.x:p.x+v.x) || bounce.y!=(hit?p.y:p.y+v.y))return 9;
        if(bounce.vx!=(hit&&(hx||!hy)?-e.x*v.x:v.x) || bounce.vy!=(hit&&(hy||!hx)?-e.x*v.y:v.y))return 10;
        if(fluffy_probe(grid,p.x,p.y,28,28,0)!=TestBox(p,size))return 11;
        if(fluffy_probe(grid,p.x,p.y,28,28,1)!=(solid(p.x+14,p.y+19)||solid(p.x-14,p.y+19)))return 12;
        Rect r{p.x,p.y,100,80};
        auto margin=fluffy_margin(r,v.x,v.y);
        if(margin.x!=p.x+v.x || margin.y!=p.y+v.y || margin.w!=100-2*v.x || margin.h!=80-2*v.y)return 13;
        if(!fluffy_inside(r,p.x,p.y)||fluffy_inside(r,p.x+100,p.y)||fluffy_inside(r,p.x,p.y+80))return 14;
        for(int axis:{0,1})for(int side:{-1,0,1}){
            float len=axis?100:80, start=axis?p.x:p.y;
            float a=side<0?v.x:side>0?len-v.x:len/2-v.x/2;
            float b=side>0?v.x:side<0?len-v.x:a;
            float next=side>0?start+len-v.x:side<0?start+v.x:start+len/2+v.x/2;
            auto pair=fluffy_partition(r,v.x,axis,side);
            Rect first=r,second=r;
            if(axis){first.w=a;second.x=next;second.w=b;}
            else{first.h=a;second.y=next;second.h=b;}
            if(std::memcmp(&first,&pair.first,sizeof r)||std::memcmp(&second,&pair.second,sizeof r))return 15;
        }
        auto m=fluffy_move_box({tiles,32,32,1,3},p.x,p.y,v.x,v.y,size.x,size.y,e.x,e.y);
        OriginalBox(&p,&v,size,e,&ground);
        float values[]={p.x,p.y,v.x,v.y};
        if(std::memcmp(&m,values,sizeof(values))||ground!=m.grounded)return 1;
        float aspect=(gen()%4000+1)/1000.f,zoom=(gen()%100+1)*.1f;
        float h=std::sqrt(1150000.f)/std::sqrt(aspect),w=h*aspect;
        if(w>1500){w=1500;h=w/aspect;}
        if(h>1050){h=1050;w=h*aspect;}
        auto view=fluffy_view(aspect,zoom);
        if(view.a!=w*zoom || view.b!=h*zoom)return 2;
        auto split=fluffy_split(p.x,w,e.y);
        if(split.a!=w/2-e.y/2 || split.b!=p.x+w/2+e.y/2)return 3;
        int64_t t=gen(),pred=t+gen()%500000000,step=20000000;
        float mix=sample()/100;
        int lag=i%20-1;
        int64_t low=lag<0?t:std::max(t,pred-lag*step);
        int64_t smooth=std::clamp(low+int64_t(mix*(pred-low)),low,pred);
        auto tick=fluffy_tick(t,pred,mix,50,1000000000,lag);
        if(tick.index!=smooth/step+1 || tick.intra!=(smooth%step)/float(step))return 4;
    }
    for(int a=0;a<64;++a)for(int b=0;b<64;++b){
        int p=0,r=0,n=a;
        while(n!=b){n=(n+1)&63;if(n&1)++p;else ++r;}
        auto c=fluffy_count_input(a,b,63);
        if(c.presses!=p||c.releases!=r)return 5;
    }
    for(int a=0;a<1024;++a)for(int b=0;b<1024;++b){
        if(fluffy_ack(a,b,1024)!=(((b-a)&1023)<=512))return 6;
        for(int split:{4,6})for(unsigned f=0;f<4;++f){
            unsigned size=(b*5+a)% (1<<(6+split)), seq=f&1?a:0;
            unsigned bytes=fluffy_pack(f,size,seq,split);
            unsigned mask=(1u<<split)-1;
            if((bytes&255)!=((f<<6)|(size>>split)) || ((bytes>>8)&255)!=((size&mask)|((seq>>2)&~mask)) || (bytes>>16)!=(seq&255))return 7;
            auto h=fluffy_unpack(bytes,bytes>>8,bytes>>16,split,1);
            if(h.flags!=int(f)||h.size!=int(size)||h.sequence!=((f&1)?a:-1))return 8;
        }
    }
    std::puts("PASS: 100000 collision, clock, viewport and UI cases each; 4096 input pairs; 1048576 ACK pairs; 8388608 headers");
}
