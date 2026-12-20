#include "cursor_state.h"
#pragma once
#include <game/editor/editor.h>
#include <game/editor/auto_map.h>
#include <game/editor/mapitems/layer_tiles.h>
#include <queue>

namespace FluffyStars
{
struct CField
{
	int W=0,H=0,Style=-1;
	std::vector<unsigned char> Cell,Star,Links,Blocks,Pattern;
	CTile Walls[256]{};
	bool WallsReady=false;
	std::vector<CTile> Ice;
	std::vector<int> Starts;
	bool Routed=false;
	int Origin=-1;
	unsigned Salt=0;
	vec2 Center(int I) const {return vec2((I%W)*32+16,(I/W)*32+16);}
	int At(vec2 P) const {return P.x<0||P.y<0||P.x>=W*32||P.y>=H*32?-1:int(P.y/32)*W+int(P.x/32);}
	template<class F> void Neighbors(int I,F Visit) const
	{
		if(I%W)Visit(I-1);
		if(I%W+1<W)Visit(I+1);
		if(I>=W)Visit(I-W);
		if(I+W<W*H)Visit(I+W);
	}
	void Build(CCollision *C)
	{
		Salt=unsigned(time_get());
		W=C->GetWidth(); H=C->GetHeight();
		if(W<=0||H<=0||int64_t(W)*H>8000000){W=H=-1;return;}
		Cell.resize(W*H);
		Blocks.resize(W*H);
		for(int I=0;I<W*H;++I)
		{
			const int Tile=C->GetTileIndex(I);
			if(Tile==TILE_SOLID||Tile==TILE_NOHOOK)Blocks[I]=Tile;
			for(int T:{Tile,C->GetFrontTileIndex(I)})
			{
				if(T==TILE_SOLID||T==TILE_NOHOOK||T==TILE_DEATH)Cell[I]=1;
				if(T==TILE_FREEZE||T==TILE_DFREEZE||T==TILE_LFREEZE)Cell[I]=2;
				if(T==TILE_START)Starts.push_back(I);
				if(T==TILE_FINISH&&!Cell[I])Cell[I]=3;
			}
		}
	}
	// Two weighted searches. Penalizing the first trail finds alternate corridors.
	void Route(CCollision *C)
	{
		Routed=true;
		Star.assign(Cell.size(),0);
		Links.assign(Cell.size(),0);
		if(Starts.empty()||std::find(Cell.begin(),Cell.end(),3)==Cell.end())return;
		std::vector<unsigned char> Clearance(Cell.size(),5);
		std::queue<int> Wave;
		for(int I=0;I<W*H;I++)if(Cell[I]==1||Cell[I]==2){Clearance[I]=0;Wave.push(I);}
		while(!Wave.empty())
		{
			int I=Wave.front();Wave.pop();
			Neighbors(I,[&](int J){if(Clearance[J]>Clearance[I]+1){Clearance[J]=Clearance[I]+1;Wave.push(J);}});
		}
		for(int Pass=0;Pass<2;++Pass)
		{
			using Node=std::pair<int,int>;
			std::priority_queue<Node,std::vector<Node>,std::greater<Node>> Q;
			std::vector<int> D(Cell.size(),INT_MAX),Prev(Cell.size(),-1);
			for(int I:Starts)if(Clearance[I]){D[I]=0;Q.emplace(0,I);}
			bool Used[256]={};
			while(!Q.empty())
			{
				auto [Cost,I]=Q.top();Q.pop();
				if(Cost!=D[I])continue;
				if(Cell[I]==3)
				{
					for(int J=I;J>=0;J=Prev[J])
					{
						Star[J]=Clearance[J]<2?3:Clearance[J]<4?2:1;
						if(Prev[J]<0&&Pass==0)Origin=J;
						// Only join actual path edges. Never draw across a teleport.
						int A=Prev[J];
						if(A>=0 && A/W==J/W && std::abs(J-A)==1)
							Links[std::min(A,J)] |= A<J ? 1 : 2;
						else if(A>=0 && std::abs(J-A)==W)
							Links[std::min(A,J)] |= A<J ? 4 : 8;
					}
					break;
				}
				auto Visit=[&](int J){
					if(J<0||!Clearance[J])return;
					int N=Cost+10+(5-Clearance[J])*2+(Star[J]?14:0);
					if(N<D[J]){Prev[J]=I;D[J]=N;Q.emplace(N,J);}
				};
				int T=std::max(C->IsTeleport(I),C->IsEvilTeleport(I));
				if(T>0&&T<256&&!C->TeleOuts(T-1).empty())
				{
					if(!Used[T])for(vec2 P:C->TeleOuts(T-1))Visit(At(P));
					Used[T]=true;
				}
				else Neighbors(I,Visit);
			}
		}
		dbg_msg("stars","starts=%d finish=%d stars=%d",int(Starts.size()),int(std::count(Cell.begin(),Cell.end(),3)),int(std::count_if(Star.begin(),Star.end(),[](int V){return V!=0;})));
	}
	// Basic Walls uses one run with eight neighbours. Evaluate every possible
	// neighbourhood in a small scratch layer, keeping editor history off the map.
	void PrepareWalls(CGameClient *G)
	{
		WallsReady=true;
		auto Map=std::make_unique<CEditorMap>(static_cast<CEditor *>(G->Editor()));
		CAutomapper Rules(Map.get());
		Rules.Load("ddnet_walls");
		if(!Rules.ConfigNamesNum())return;
		CLayerTiles Layer(Map.get(),64,64);
		constexpr int X[]={-1,0,1,-1,1,-1,0,1};
		constexpr int Y[]={-1,-1,-1,0,0,1,1,1};
		auto Sample=[](int M){return (M/16*4+1)*64+M%16*4+1;};
		for(int M=0;M<256;++M)
		{
			Layer.m_pTiles[Sample(M)].m_Index=1;
			for(int B=0;B<8;++B)
				if(M&(1<<B))Layer.m_pTiles[Sample(M)+Y[B]*64+X[B]].m_Index=1;
		}
		Rules.Proceed(&Layer,&Layer,-1,0,197);
		for(int M=0;M<256;++M)Walls[M]=Layer.m_pTiles[Sample(M)];
		Pattern.resize(Blocks.size());
		for(int I=0;I<W*H;++I)
		{
			if(!Blocks[I])continue;
			for(int B=0;B<8;++B)
			{
				const int Nx=I%W+X[B],Ny=I/W+Y[B];
				if(Nx>=0&&Nx<W&&Ny>=0&&Ny<H&&Blocks[Ny*W+Nx]==Blocks[I])
					Pattern[I]|=1<<B;
			}
		}
	}
	void Automap(CGameClient *G,int Mode)
	{
		Style=Mode;Ice.clear();
		if(!Mode||!W||Cell.size()>2500000)return;
		auto Map=std::make_unique<CEditorMap>(static_cast<CEditor *>(G->Editor()));
		CAutomapper Rules(Map.get());Rules.Load("basic_freeze");
		if(Rules.ConfigNamesNum()<Mode)return;
		CLayerTiles Layer(Map.get(),W,H);
		for(int I=0;I<W*H;I++)if(Cell[I]==2)Layer.m_pTiles[I].m_Index=4;
		Rules.Proceed(&Layer,&Layer,-1,Mode-1,197);
		Ice.assign(Layer.m_pTiles,Layer.m_pTiles+W*H);
	}
};
static CField Field;
static IGraphics::CTextureHandle Texture,WallTexture;
static int Owner=-1;
static bool OwnPause=false;
static int64_t Begin=0;
static vec2 Cursor,Follow;
static void Stop(CGameClient *G)
{
	if(OwnPause&&Owner>=0&&Owner==G->m_Snap.m_LocalClientId&&G->m_aClients[Owner].m_Paused)
		G->m_Chat.SendChat(0,"/pause");
	State=0;OwnPause=false;
}
static void Toggle(IConsole::IResult *,void *pData)
{
	auto *G=static_cast<CGameClient *>(pData);
	if(State==1){State=3;return;}
	if(State){Stop(G);return;}
	Owner=G->m_Snap.m_LocalClientId;
	if(G->Client()->State()!=IClient::STATE_ONLINE||Owner<0)return;
	OwnPause=!G->m_aClients[Owner].m_Paused;
	if(OwnPause)G->m_Chat.SendChat(0,"/pause");
	State=1;Begin=time_get();
}
static void Move(CGameClient *G,float X,float Y)
{
	if(time_get()-Begin<time_freq()/5)return;
	vec2 Delta=vec2(X,Y)*std::clamp(G->m_Camera.m_Zoom*.42f,.12f,1.5f);
	int Steps=std::clamp(int(length(Delta)/3)+1,1,4096);
	for(int K=1;K<=Steps;K++)
	{
		vec2 P=Cursor+Delta*(float(K)/Steps);
		int I=Field.At(P);
		if(I<0||Field.Cell[I]==1){Cursor+=Delta*(float(K-1)/Steps);return;}
		if(Field.Cell[I]==2)
		{
			Cursor=Field.Center(Field.Origin>=0?Field.Origin:Field.Starts.front());
			G->m_Chat.AddLine(-1,0,"Fluffy • Фриз! Возврат на старт.");
			return;
		}
		int T=std::max(G->Collision()->IsTeleport(I),G->Collision()->IsEvilTeleport(I));
		if(T>0&&!G->Collision()->TeleOuts(T-1).empty())
		{
			Cursor=G->Collision()->TeleOuts(T-1).front();
			for(vec2 Exit:G->Collision()->TeleOuts(T-1))
			{
				int J=Field.At(Exit);
				if(J>=0&&Field.Star[J]){Cursor=Exit;break;}
			}
			return;
		}
		if(Field.Cell[I]==3)
		{
			G->m_Chat.AddLine(-1,0,"Fluffy • Финиш!");Stop(G);return;
		}
	}
	Cursor+=Delta;
}
static void Draw(CGameClient *G)
{
	if(G->Client()->State()!=IClient::STATE_ONLINE)return;
	if(!State && g_Config.m_FcHexxedxx)return;
	if(!State&&(!g_Config.m_ClOverlayEntities||(!g_Config.m_FcAutoIce&&!g_Config.m_FcStars&&!g_Config.m_FcBlockMap&&!g_Config.m_FcMeteor)))return;
	if(Field.W==0)Field.Build(G->Collision());
	if(Field.W<=0){if(State)Stop(G);return;}
	if(State)
	{
		if(Owner!=G->m_Snap.m_LocalClientId){State=0;return;}
		if(!G->m_aClients[Owner].m_Paused)
		{
			if(State==2||time_get()-Begin>time_freq()*4)
			{
				G->m_Chat.AddLine(-1,0,"Fluffy • Сервер не подтвердил паузу.");
				State=0;
			}
			return;
		}
		if(State==3){Stop(G);return;}
		if(State==1)
		{
			if(!Field.Routed)Field.Route(G->Collision());
			if(Field.Origin<0){G->m_Chat.AddLine(-1,0,"Fluffy • Нет пути от старта к финишу без фриза.");Stop(G);return;}
			Cursor=Field.Center(Field.Origin>=0?Field.Origin:Field.Starts.front());Follow=Cursor;Begin=time_get();State=2;
			G->m_Chat.AddLine(-1,0,"Fluffy • Веди звезду до финиша. Esc — выход.");
		}
		const vec2 Offset=Cursor-Follow;
		const float Radius=std::max(16.f,90.f*G->m_Camera.m_Zoom);
		if(length(Offset)>Radius)Follow=Cursor-normalize(Offset)*Radius;
		G->m_Controls.m_aMousePos[g_Config.m_ClDummy]=Follow;
	}
	auto *R=G->Graphics();
	auto Old=R->GetScreen();
	auto CameraCenter=G->m_Camera.m_Center;
	auto View=R->MapScreenToWorld(CameraCenter.x,CameraCenter.y,100,100,100,0,0,R->ScreenAspect(),G->m_Camera.m_Zoom);
	R->MapScreen(View);
	int X0=std::max(0,int(View.m_TopLeft.x/32)),X1=std::min(Field.W,1+int(View.m_BottomRight.x/32));
	int Y0=std::max(0,int(View.m_TopLeft.y/32)),Y1=std::min(Field.H,1+int(View.m_BottomRight.y/32));
	auto TileQuad=[&](int X,int Y,CTile T){
		float U=(T.m_Index%16)/16.f,V=(T.m_Index/16)/16.f;
		float A=U+0.001f,B=U+0.0615f,C=V+0.001f,D=V+0.0615f;
		if(T.m_Flags&TILEFLAG_XFLIP)std::swap(A,B);
		if(T.m_Flags&TILEFLAG_YFLIP)std::swap(C,D);
		if(T.m_Flags&TILEFLAG_ROTATE)R->QuadsSetSubsetFree(A,D,A,C,B,C,B,D);
		else R->QuadsSetSubset(A,C,B,D);
		IGraphics::CQuadItem Q(X*32+16,Y*32+16,32,32);R->QuadsDraw(&Q,1);
	};
	const float Opacity=State?1.f:g_Config.m_ClOverlayEntities*.01f;
	if(g_Config.m_FcBlockMap)
	{
		if(!Field.WallsReady)Field.PrepareWalls(G);
		if(!WallTexture.IsValid())WallTexture=R->LoadTexture("mapres/ddnet_walls.png",IStorage::TYPE_ALL);
		if(WallTexture.IsValid()&&!Field.Pattern.empty())
		{
			const auto HookColor=color_cast<ColorRGBA>(ColorHSLA(g_Config.m_FcHookColor,false));
			const auto NoHookColor=color_cast<ColorRGBA>(ColorHSLA(g_Config.m_FcNoHookColor,false));
			R->TextureSet(WallTexture);
			R->QuadsBegin();
			for(int Y=Y0;Y<Y1;++Y)for(int X=X0;X<X1;++X)
			{
				const int I=Y*Field.W+X;
				if(!Field.Blocks[I])continue;
				const CTile T=Field.Walls[Field.Pattern[I]];
				if(!T.m_Index)continue;
				const bool Hook=Field.Blocks[I]==TILE_SOLID;
				const float Shade=.94f+.06f*sinf(.19f*X+.32f*Y);
				const auto &Color=Hook?HookColor:NoHookColor;
				R->SetColor(Color.r*Shade,Color.g*Shade,Color.b*Shade,.96f*Opacity);
				TileQuad(X,Y,T);
			}
			R->QuadsEnd();
		}
	}
	int Style=g_Config.m_FcAutoIce;
	if(Field.Style!=Style)Field.Automap(G,Style);
	if(!Field.Ice.empty() && (State||g_Config.m_ClOverlayEntities))
	{
		if(!Texture.IsValid())Texture=R->LoadTexture("mapres/basic_freeze.png",IStorage::TYPE_ALL);
		if(Texture.IsValid())
		{
			R->TextureSet(Texture);R->QuadsBegin();R->SetColor(0.5f,0.83f,1.f,0.84f);
			for(int Y=Y0;Y<Y1;Y++)for(int X=X0;X<X1;X++)
			{
				auto T=Field.Ice[Y*Field.W+X];
				if(!T.m_Index)continue;
				TileQuad(X,Y,T);
			}
			R->QuadsEnd();
		}
	}
	R->TextureClear();R->QuadsBegin();
	auto Spark=[&](vec2 Pos,float Size,ColorRGBA Col){
		R->SetColor(Col);
		for(int S:{-1,1})for(int T:{-1,1})
		{
			IGraphics::CFreeformItem Q(Pos.x,Pos.y,Pos.x+S*Size,Pos.y,Pos.x,Pos.y+T*Size,Pos.x+S*Size*.22f,Pos.y+T*Size*.22f);
			R->QuadsDrawFreeform(&Q,1);
		}
	};
	if(g_Config.m_FcMeteor && G->m_Camera.m_Zoom<6.f)
	{
		// Moving world-space particles. Clip the head and each trail segment
		// against the block type, including boundaries between unlike materials.
		const float Time=G->Client()->GlobalTime();
		auto Inside=[&](vec2 P,int Type,float Radius){
			for(int Dx:{-1,1})for(int Dy:{-1,1})
			{
				int J=Field.At(P+vec2(Dx*Radius,Dy*Radius));
				if(J<0||Field.Blocks[J]!=Type)return false;
			}
			return true;
		};
		for(int Y=Y0;Y<Y1;++Y)for(int X=X0;X<X1;++X)
		{
			const int Type=Field.Blocks[Y*Field.W+X];
			if(!Type)continue;
			const bool Hook=Type==TILE_SOLID;
			unsigned Seed=(unsigned(X)*73856093u)^(unsigned(Y)*19349663u);
			Seed=(Seed^(Seed>>16))*0x85ebca6bu;
			const float Phase=(Seed&65535)*.000095874f;
			const vec2 Dust(X*32+4+((Seed>>16)%24),Y*32+4+((Seed>>24)%24));
			Spark(Dust,1.35f,ColorRGBA(.78f,.86f,1.f,Opacity*(.45f+.29f*sinf(Time*2+Phase))));
			// Each emitter has its own clock. Hash the birth index, never the frame.
			// Look upstream so a meteor keeps its trajectory across tile seams.
			auto Rand=[](unsigned V){
				V^=V>>16; V*=0x7feb352du; V^=V>>15; V*=0x846ca68bu; V^=V>>16;
				return float(V>>8)*(1.f/16777216.f);
			};
			for(int Row=Y-2;Row<=Y;++Row)
			{
				const unsigned Source=unsigned(X)*73856093u ^ unsigned(Row)*19349663u ^ Field.Salt;
				const float Period=1.75f+Rand(Source)*1.45f;
				const float Clock=Time+Period*Rand(Source+1);
				const int Cycle=int(floorf(Clock/Period));
				const unsigned Birth=Source+unsigned(Cycle)*0x9e3779b9u;
				const float Age=Clock-Cycle*Period-Rand(Birth+2)*.44f;
				const float Duration=.75f+Rand(Birth+3)*.52f;
				if(Age<0.f||Age>=Duration||Rand(Birth+4)<.12f)continue;
				const float Progress=Age/Duration;
				const float Distance=38.f+Rand(Birth+5)*43.f;
				const float Py=Row*32.f+Progress*Distance;
				if(Py<Y*32||Py>=(Y+1)*32)continue;
				const float Start=5.f+22.f*Rand(Birth+6);
				const float Drift=5.f+22.f*Rand(Birth+7)-Start;
				const vec2 Head(X*32+Start+Drift*Progress,Py);
				if(!Inside(Head,Type,1.f))continue;
				const float Size=(1.65f+1.6f*Rand(Birth+8))*std::min(1.f,std::min(Progress,1.f-Progress)*9.f);
				const vec2 Step=vec2(-Drift/Distance,-1.f)*(1.3f+Rand(Birth+9)*1.4f);
				const float Bright=Opacity*std::min(1.f,Size);
				ColorRGBA Tint=Hook?ColorRGBA(.35f,.83f,1,1):ColorRGBA(1,.54f,.91f,1);
				for(int J=0;J<6;++J)
				{
					const vec2 A=Head+Step*float(J),B=A+Step;
					if(!Inside(B,Type,1.2f))break;
					const vec2 N(.72f-.1f*J,0.f);
					Tint.a=Bright*(.68f-.105f*J);
					R->SetColor(Tint);
					IGraphics::CFreeformItem Trail(A-N,A+N,B-N,B+N);
					R->QuadsDrawFreeform(&Trail,1);
				}
				if(Inside(Head,Type,Size*1.6f))
				{
					Tint.a=.42f*Bright;
					Spark(Head,Size*1.6f,Tint);
				}
				Spark(Head,Inside(Head,Type,Size)?Size:1.f,ColorRGBA(.92f,.96f,1.f,Bright));
			}
		}
	}
	const float RouteAlpha=(100-g_Config.m_FcRouteTransparency)*.01f;
	if(g_Config.m_FcStars && RouteAlpha>0.f)
	{
		if(!Field.Routed)Field.Route(G->Collision());
		ColorRGBA Colors[3];int K=0;
		for(auto Value:{g_Config.m_FcEasy,g_Config.m_FcMedium,g_Config.m_FcHard}){
			Colors[K]=color_cast<ColorRGBA>(ColorHSLA(Value,false));
			Colors[K++].a=RouteAlpha;
		}
		const float Time=G->Client()->GlobalTime();
		const int Id=G->m_Snap.m_LocalClientId;
		const bool Active=State==2 || (Id>=0 && G->m_Snap.m_pLocalCharacter && !G->m_aClients[Id].m_Paused);
		const vec2 Focus=State==2 ? Cursor : (Active ? G->m_aClients[Id].m_RenderPos : vec2(0,0));
		struct CLight { vec2 Pos; ColorRGBA Color; float Power,Size; };
		auto Light=[&](int I) {
			const vec2 Center=Field.Center(I);
			const vec2 Delta=Center-Focus;
			const float Dist=length(Delta);
			float Power=Active ? std::max(0.f,1.f-Dist/155.f) : 0.f;
			Power=Power*Power*(3.f-2.f*Power);
			const float Phase=float((unsigned(I)*2654435761u)>>16)*0.000095874f;
			const vec2 Drift(sinf(Time*1.13f+Phase),cosf(Time*.87f+Phase*2.f));
			const vec2 Push=Delta*(6.f*Power/(Dist+9.f));
			const float Twinkle=.5f+.5f*cosf(Time*2.3f+Phase);
			return CLight{Center+Drift*3.1f+Push,Colors[Field.Star[I]-1],Power,3.8f+2.3f*Twinkle+2.f*Power};
		};
		auto Connect=[&](CLight A,CLight B,int Direction) {
			const vec2 D=B.Pos-A.Pos;
			const float Power=(A.Power+B.Power)*.5f;
			const vec2 N=normalize(vec2(-D.y,D.x))*(.48f+Power*.33f);
			ColorRGBA Color((A.Color.r+B.Color.r)*.5f,(A.Color.g+B.Color.g)*.5f,(A.Color.b+B.Color.b)*.5f,1.f);
			Color.a=RouteAlpha*(.36f+.38f*Power);
			R->SetColor(Color);
			IGraphics::CFreeformItem Line(A.Pos-N,B.Pos-N,A.Pos+N,B.Pos+N);
			R->QuadsDrawFreeform(&Line,1);
			if(Power>.02f)
			{
				float T=fmodf(Time*1.25f,1.f);
				if(Direction==2)T=1.f-T;
				Spark(A.Pos+D*T,2.4f,ColorRGBA(1,1,1,RouteAlpha*Power*sinf(T*3.141593f)));
			}
		};
		for(int Pass=0;Pass<2;Pass++)
		for(int Y=std::max(0,Y0-1);Y<std::min(Field.H,Y1+1);Y++)
		for(int X=std::max(0,X0-1);X<std::min(Field.W,X1+1);X++)
		{
			const int I=Y*Field.W+X;
			if(!Field.Star[I])continue;
			const auto A=Light(I);
			if(!Pass)
			{
				const int Mask=Field.Links[I];
				if(Mask&3)Connect(A,Light(I+1),Mask&3);
				if(Mask&12)Connect(A,Light(I+Field.W),Mask>>2);
				continue;
			}
			auto Glow=A.Color;
			Glow.a=RouteAlpha*(.12f+.17f*A.Power);
			Spark(A.Pos,A.Size*1.65f,Glow);
			Spark(A.Pos,A.Size,A.Color);
			Spark(A.Pos,A.Size*.46f,ColorRGBA(1,1,1,RouteAlpha*(.65f+.35f*A.Power)));
		}
	}
	if(State==2){Spark(Cursor,18,ColorRGBA(0.5f,0.1f,1,1));Spark(Cursor,12,ColorRGBA(1,1,1,1));}
	R->QuadsEnd();R->MapScreen(Old);
}
}
