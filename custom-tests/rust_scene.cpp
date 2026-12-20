#include <cmath>
#include <cstdio>
#include <random>
struct Vec { float x,y; };
struct Packet { int ack,count; };
extern "C" Vec fluffy_contact(float,float,float,float,float,float);
extern "C" unsigned fluffy_packet(unsigned,unsigned,unsigned);
extern "C" Packet fluffy_read_packet(unsigned char,unsigned char,unsigned char);
extern "C" void fluffy_rotate(void *,size_t,size_t,size_t,float,float,float,float);
int main()
{
	for(unsigned f=0;f<64;++f)
		for(unsigned a=0;a<1024;++a)
			for(unsigned n=0;n<256;++n)
			{
				unsigned h=fluffy_packet(f,a,n);
				auto p=fluffy_read_packet(h,h>>8,h>>16);
				if((h&255)!=((f<<2)|(a>>8)) || ((h>>8)&255)!=(a&255) || (h>>16)!=n || p.ack!=int(a) || p.count!=int(n)) return 1;
			}
	std::mt19937 gen(123);
	auto randf=[&](){return float(int(gen()%20001)-10000)/100.f;};
	for(int i=0;i<100000;++i)
	{
		float x=i%10?randf():0,y=i%10?randf():0,t=randf(),c=std::cos(t),s=std::sin(t);
		float d=float(gen()%3500)/100.f, speed=std::sqrt(x*x+y*y), w=.5f;
		if(speed>.0001f) {float inv=1.f/speed; w=1-(x*inv*c+y*inv*s+1)/2;}
		auto v=fluffy_contact(x,y,c,s,28,d);
		float a=28*1.45f-d;
		if(v.x!=(x+c*a*(w*.75f))*.85f || v.y!=(y+s*a*(w*.75f))*.85f) return 2;
		struct Vertex {int tag; float x,y,u;};
		Vertex vertices[6];
		for(int j=0;j<6;++j) vertices[j]={j,x+j,y-j,42};
		int count=i%2?4:6;
		fluffy_rotate(vertices,sizeof(Vertex),sizeof(int),count,3,-4,c,s);
		for(int j=0;j<6;++j)
		{
			float dx=x+j-3,dy=y-j+4;
			auto b=vertices[j];
			if(b.tag!=j || b.u!=42 || b.x!=(j<count?dx*c-dy*s+3:x+j) || b.y!=(j<count?dx*s+dy*c-4:y-j)) return 3;
		}
	}
	puts("PASS 16777216 packets, 100000 contacts and vertex batches");
}
