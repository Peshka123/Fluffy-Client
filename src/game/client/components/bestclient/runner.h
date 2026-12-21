#pragma once
#include <game/client/laser_data.h>
#include <game/client/projectile_data.h>
#include <array>
#include <game/client/prediction/entities/projectile.h>
#include <future>
#include <limits>

namespace FluffyRun
{
struct CCell
{
	unsigned char m_Blocked, m_Goal;
	signed char m_BoostX, m_BoostY;
	int m_Exit;
	unsigned m_Delay;
};
static_assert(sizeof(CCell)==12);
extern "C" void fluffy_route(const CCell *, int, int, unsigned *);
struct CBeam { vec2 m_A, m_B; bool m_Door; };
struct CPlan
{
	int m_Id=-1, m_Slot=-1, m_Tick=-1, m_Width=0, m_Height=0;
	bool m_Started=false, m_Valid=false;
	unsigned m_Signature=0;
	std::vector<unsigned> m_Cost;
	std::vector<CBeam> m_Beams;
	std::array<std::vector<std::pair<vec2,vec2>>,20> m_Shots;
	std::vector<int> m_Detours;
	int m_LastProgress=-1;
	float m_BestRemaining=1e9f;
	std::future<std::vector<unsigned>> m_Pending;
	std::unique_ptr<CGameWorld> m_Probe;
	CNetObj_PlayerInput m_Input{};
};
static CPlan Plan;
static void Stop(const char *pReason)
{
	Enabled=false;
	Status=pReason;
	Plan=CPlan{};
}
static bool Active(CGameWorld &World,int Team,int Number)
{
	return Number<=0 || Number>=(int)World.Switchers().size() || Team<0 || Team>=NUM_DDRACE_TEAMS || World.Switchers()[Number].m_aStatus[Team];
}
static bool Hazard(int T)
{
	return T==TILE_DEATH || T==TILE_FREEZE || T==TILE_DFREEZE || T==TILE_LFREEZE;
}
static bool Closed(CGameWorld &World,int Team,int Index)
{
	auto *C=World.Collision();
	CDoorTile D{};
	C->GetDoorTile(Index,&D);
	return (D.m_Index && Active(World,Team,D.m_Number)) ||
		(Hazard(C->GetSwitchType(Index)) && Active(World,Team,C->GetSwitchNumber(Index)));
}
static float SegmentDistance(vec2 P,vec2 A,vec2 B)
{
	const vec2 Delta=B-A;
	const float Den=dot(Delta,Delta);
	return distance(P,A+Delta*(Den>0.f?std::clamp(dot(P-A,Delta)/Den,0.f,1.f):0.f));
}
// When anti-ping weapons is off the prediction world omits server projectiles.
// Cache their swept paths once per tick, never once per candidate.
static void ObserveShot(CGameClient *G, CGameWorld &World, const CSnapEntities &Ent, int Team)
{
	const auto &Item=Ent.m_Item;
	if(World.GetEntity(Item.m_Id,CGameWorld::ENTTYPE_PROJECTILE))return;
	const auto Shot=ExtractProjectileInfo(Item.m_Type,Item.m_pData,&World,Ent.m_pDataEx);
	if(Shot.m_Owner==Plan.m_Id || !Active(World,Team,Shot.m_SwitchNumber) ||
		Shot.m_TuneZone<0 || Shot.m_TuneZone>=TuneZone::NUM)return;
	const auto *T=G->GetTuning(Shot.m_TuneZone);
	float Curvature,Speed;
	switch(Shot.m_Type)
	{
	case WEAPON_GUN: Curvature=T->m_GunCurvature;Speed=T->m_GunSpeed;break;
	case WEAPON_GRENADE: Curvature=T->m_GrenadeCurvature;Speed=T->m_GrenadeSpeed;break;
	case WEAPON_SHOTGUN: Curvature=T->m_ShotgunCurvature;Speed=T->m_ShotgunSpeed;break;
	default:return;
	}
	const int64_t Age=int64_t(World.GameTick())-Shot.m_StartTick;
	if(Age<0 || Age>World.GameTickSpeed()*30)return;
	const float Step=1.f/World.GameTickSpeed();
	vec2 A=CalcPos(Shot.m_StartPos,Shot.m_StartVel,Curvature,Speed,Age*Step);
	for(size_t i=0;i<Plan.m_Shots.size();i++)
	{
		vec2 B=CalcPos(Shot.m_StartPos,Shot.m_StartVel,Curvature,Speed,(Age+i+1)*Step);
		if(!std::isfinite(length(B-A)) || length(B-A)>512.f)break;
		vec2 Hit;
		const bool Wall=World.Collision()->IntersectLine(A,B,&Hit,nullptr)!=0;
		Plan.m_Shots[i].emplace_back(A,Wall?Hit:B);
		if(Wall)break;
		A=B;
	}
}
static unsigned ReadBeams(CGameClient *G,CGameWorld &World,int Team)
{
	Plan.m_Beams.clear();
	for(auto &Shots:Plan.m_Shots)Shots.clear();
	unsigned Hash=2166136261u;
	auto Mix=[&](int V){Hash=(Hash^unsigned(V))*16777619u;};
	Mix(Team);
	for(int i=1;i<(int)World.Switchers().size();i++)Mix(Active(World,Team,i));
	for(const auto &Ent:G->SnapEntities())
	{
		const auto &Item=Ent.m_Item;
		if(Item.m_Type==NETOBJTYPE_PROJECTILE || Item.m_Type==NETOBJTYPE_DDRACEPROJECTILE || Item.m_Type==NETOBJTYPE_DDNETPROJECTILE)
		{
			ObserveShot(G,World,Ent,Team);
			continue;
		}
		if(Item.m_Type!=NETOBJTYPE_LASER && Item.m_Type!=NETOBJTYPE_DDNETLASER)continue;
		const auto Data=ExtractLaserInfo(Item.m_Type,Item.m_pData,&World,Ent.m_pDataEx);
		if((Data.m_Type!=LASERTYPE_DOOR && Data.m_Type!=LASERTYPE_FREEZE) ||
			!Active(World,Team,Data.m_SwitchNumber))continue;
		const bool Door=Data.m_Type==LASERTYPE_DOOR;
		Plan.m_Beams.push_back({Data.m_From,Data.m_To,Door});
		if(Door){Mix(Item.m_Id);Mix(round_to_int(Data.m_To.x));Mix(round_to_int(Data.m_To.y));}
	}
	return Hash;
}
static bool Touches(CCollision *C,vec2 Pos,int Tile)
{
	for(int x:{-1,0,1})for(int y:{-1,0,1})
	{
		const int i=C->GetPureMapIndex(Pos+vec2(x,y)*(28.f/3.f));
		if(C->GetTileIndex(i)==Tile || C->GetFrontTileIndex(i)==Tile)return true;
	}
	return false;
}
static void Build(CGameWorld &World,int Team,unsigned Hash)
{
	auto *C=World.Collision();
	const int W=C->GetWidth(),H=C->GetHeight();
	if(W<=0 || H<=0 || int64_t(W)*H>2000000){Stop("Карта слишком большая");return;}
	std::vector<CCell> Cells(W*H);
	bool Start=false,Finish=false;
	for(int i=0;i<W*H;i++)
	{
		auto &Cell=Cells[i];
		const int T=C->GetTileIndex(i),F=C->GetFrontTileIndex(i);
		Cell.m_Blocked=T==TILE_SOLID || T==TILE_NOHOOK || Hazard(T) || Hazard(F) || Closed(World,Team,i);
		if(Cell.m_Blocked)continue;
		if(T==TILE_START || F==TILE_START){Start=true;Cell.m_Goal=1;}
		if(T==TILE_FINISH || F==TILE_FINISH){Finish=true;Cell.m_Goal=2;}
		if(C->IsSpeedup(i))
		{
			vec2 Dir{};int Force=0,Max=0,Type=0;
			C->GetSpeedup(i,&Dir,&Force,&Max,&Type);
			Cell.m_BoostX=round_to_int(Dir.x*std::min(Force,55));
			Cell.m_BoostY=round_to_int(Dir.y*std::min(Force,55));
		}
		const int Tele=std::max(C->IsTeleport(i),C->IsEvilTeleport(i));
		if(Tele>0)
		{
			const auto &Out=C->TeleOuts(Tele-1);
			if(Out.size()==1)Cell.m_Exit=1+C->GetPureMapIndex(Out[0]);
		}
	}
	if(!Finish){Stop("На карте не найден финиш");return;}
	for(const auto &B:Plan.m_Beams)
	{
		if(!B.m_Door)continue;
		const int Steps=std::clamp(int(distance(B.m_A,B.m_B)/8.f),1,8192);
		for(int j=0;j<=Steps;j++)Cells[C->GetPureMapIndex(B.m_A+(B.m_B-B.m_A)*(float(j)/Steps))].m_Blocked=1;
	}
	Plan.m_Started|=!Start;
	for(auto &Cell:Cells)Cell.m_Goal=Cell.m_Goal==(Plan.m_Started?2:1);
	// Repeated stalls are evidence that an apparently short branch is slow.
	for(int Index:Plan.m_Detours)
		if(Index>=0 && Index<W*H)Cells[Index].m_Delay+=1800;
	Plan.m_BestRemaining=1e9f;
	Plan.m_LastProgress=World.GameTick();
	Plan.m_Signature=Hash;
	Plan.m_Width=W;
	Plan.m_Height=H;
	Plan.m_Cost.clear();
	Plan.m_Pending=std::async(std::launch::async,[W,H,Map=std::move(Cells)](){
		std::vector<unsigned> Cost(Map.size());
		fluffy_route(Map.data(),W,H,Cost.data());
		return Cost;
	});
	Status="Расчёт маршрута";
}
static float Remaining(CCollision *C,vec2 P,vec2 &Dir)
{
	const int Index=C->GetPureMapIndex(P);
	const int W=Plan.m_Width;
	const unsigned Base=Plan.m_Cost[Index];
	float Best=1e9f;
	Dir=vec2(0,0);
	for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)
	{
		const int X=Index%W+x,Y=Index/W+y;
		if(X<0 || X>=W || Y<0 || Y>=Plan.m_Height)continue;
		const int j=Y*W+X;
		const unsigned Cost=Plan.m_Cost[j];
		if(Cost==std::numeric_limits<unsigned>::max() || (Cost>=Base && Base!=0))continue;
		if(x && y && (Plan.m_Cost[Index+x]==~0u || Plan.m_Cost[Index+y*W]==~0u))continue;
		const vec2 D=C->GetPos(j)-P;
		const float V=Cost*.32f+length(D);
		if(V<Best){Best=V;Dir=normalize(D);}
	}
	return Best;
}
static bool Threat(CGameWorld &W,int Id,int Team,vec2 Pos,int Step)
{
	for(const auto &Shot:Plan.m_Shots[Step])
		if(SegmentDistance(Pos,Shot.first,Shot.second)<18.f)return true;
	for(const auto &B:Plan.m_Beams)
		if(SegmentDistance(Pos,B.m_A,B.m_B)<(B.m_Door?14.f:17.f))return true;
	for(auto *p=W.FindFirst(CGameWorld::ENTTYPE_PROJECTILE);p;p=p->TypeNext())
	{
		auto *Shot=static_cast<CProjectile *>(p);
		if(Shot->GetOwner()==Id || (p->m_Layer==LAYER_SWITCH && !Active(W,Team,p->m_Number)))continue;
		const float T=(W.GameTick()-Shot->GetStartTick())/float(W.GameTickSpeed());
		if(T<0)continue;
		const vec2 A=Shot->GetPos(T),B=Shot->GetPos(T+1.f/W.GameTickSpeed());
		if(SegmentDistance(Pos,A,B)<18.f && !W.Collision()->IntersectLine(A,Pos,nullptr,nullptr))return true;
	}
	for(auto *p=W.FindFirst(CGameWorld::ENTTYPE_PLASMA);p;p=p->TypeNext())
		if(distance(Pos,p->m_Pos)<20.f)return true;
	return false;
}
static void Decide(CGameWorld &World,CCharacter *Chr,const CNetObj_PlayerInput &Raw)
{
	auto *C=World.Collision();
	const auto *Core=Chr->Core();
	const int Team=Chr->Team(),Id=Plan.m_Id;
	const vec2 Origin=Core->m_Pos;
	vec2 Guide;
	const float Initial=Remaining(C,Origin,Guide);
	if(Initial>1e8f){Status="Нет доступного пути";Plan.m_Valid=false;return;}
	if(Initial+8.f<Plan.m_BestRemaining)
	{
		Plan.m_BestRemaining=Initial;
		Plan.m_LastProgress=World.GameTick();
	}
	else if(World.GameTick()-Plan.m_LastProgress>World.GameTickSpeed()*2)
	{
		if(Plan.m_Detours.size()>=8)Plan.m_Detours.erase(Plan.m_Detours.begin());
		Plan.m_Detours.push_back(C->GetPureMapIndex(Origin+Guide*32.f));
		Plan.m_Cost.clear();
		Plan.m_Valid=false;
		Status="Пересчёт обхода";
		return;
	}
	const int Forward=Guide.x>.08f?1:(Guide.x<-.08f?-1:0);
	const float Speed=length(Core->m_Vel);
	const int Horizon=std::clamp(12+int(Speed*.3f),12,20);
	if(!Plan.m_Probe)Plan.m_Probe=std::make_unique<CGameWorld>();
	auto &Sim=*Plan.m_Probe;
	float Best=-1e30f;
	const int64_t Deadline=time_get_impl()+time_freq()/300;
	int Tried=0;
	auto Try=[&](int Move,bool Jump,bool Hook,vec2 Aim,int Release,int JumpAt){
		if(Tried>=6 && time_get_impl()>Deadline)return;
		Tried++;
		auto I=Raw;
		I.m_Direction=Move;I.m_Jump=Jump && JumpAt==0;I.m_Hook=Hook;
		if(Hook){I.m_TargetX=round_to_int(Aim.x*400);I.m_TargetY=round_to_int(Aim.y*400);}
		const auto First=I;
		Sim.CopyWorldClean(&World);
		Sim.m_WorldConfig.m_PredictFreeze=1;
		Sim.m_WorldConfig.m_PredictTiles=true;
		float Score=-1e30f;
		vec2 Prev=Origin;
		for(int t=0;t<Horizon;t++)
		{
			auto *Ch=Sim.GetCharacterById(Id);
			if(!Ch)return;
			if(t==Release)I.m_Hook=0;
			I.m_Jump=Jump && JumpAt==t;
			if(Threat(Sim,Id,Team,Prev,t)){Score=-100000.f+1000.f*t;break;}
			Ch->OnDirectInput(&I);
			++Sim.m_GameTick;
			Ch->OnPredictedInput(&I);
			Sim.Tick();
			Ch=Sim.GetCharacterById(Id);
			if(!Ch || FluffyAvoid::Frozen(Ch)){Score=-100000.f+1000.f*t;break;}
			const vec2 P=Ch->Core()->m_Pos;
			const float Dist=distance(Prev,P);
			const int Samples=Dist>128.f?1:1+int(Dist/8.f);
			bool Bad=false;
			for(int k=1;k<=Samples;k++)
			{
				const vec2 At=Prev+(P-Prev)*(float(k)/Samples);
				if(FluffyAvoid::UnsafeEnd(C,At) || Closed(Sim,Team,C->GetPureMapIndex(At))){Bad=true;break;}
			}
			if(Bad){Score=-100000.f+1000.f*t;break;}
			if(Touches(C,P,Plan.m_Started?TILE_FINISH:TILE_START)){Score=100000.f-1000.f*t+length(Ch->Core()->m_Vel);break;}
			vec2 Next;
			const float Left=Remaining(C,P,Next);
			if(Left>1e8f){Score=-100000.f+1000.f*t;break;}
			const float Progress=Initial-Left;
			Score=Progress+dot(Next,Ch->Core()->m_Vel)*3.f;
			Prev=P;
		}
		Score-=Jump?2.f:0.f;
		Score-=Hook?.25f:0.f;
		if(Score>Best){Best=Score;Plan.m_Input=First;}
	};
	const bool Attached=Core->m_HookState==HOOK_GRABBED || Core->m_HookState==HOOK_FLYING;
	const vec2 Held=Attached?normalize(Core->m_HookPos-Origin):Guide;
	const int Opposite=Forward?-Forward:(Core->m_Vel.x>0?-1:1);
	for(int Move:{Forward,Opposite,Forward?0:-Opposite})
	{
		Try(Move,false,false,Guide,-1,0);
		Try(Move,true,false,Guide,-1,0);
		if(Attached)Try(Move,false,true,Held,-1,0);
	}
	if(Attached)
	{
		Try(Forward,true,true,Held,-1,0);
		Try(Forward,false,true,Held,5,0);
	}
	else
	{
		const float Angle=std::atan2(Guide.y,Guide.x);
		for(float Offset:{0.f,-.6f,.6f,-1.2f,1.2f,-1.8f,1.8f,pi})
		{
			if(time_get_impl()>Deadline)break;
			vec2 Aim=direction(Angle+Offset),Hit;
			int Tele=0;
			if(C->IntersectLineTeleHook(Origin,Origin+Aim*float(Core->m_Tuning.m_HookLength),&Hit,nullptr,&Tele)!=TILE_SOLID || Tele)continue;
			Try(Forward,false,true,Aim,-1,0);
			Try(Forward,true,true,Aim,8,0);
		}
	}
	Try(Forward,true,false,Guide,-1,4);
	Plan.m_Valid=Best>-1e29f;
	Status=Best< -50000.f?"Поиск выхода из опасности":(Plan.m_Started?"К финишу":"К старту");
}
static void Mirror(int Slot,CNetObj_PlayerInput &Out)
{
	if(!Enabled || !RunnerUnlocked || !Plan.m_Valid || Slot!=Plan.m_Slot || !(Out.m_PlayerFlags&PLAYERFLAG_PLAYING))return;
	Out.m_Direction=Plan.m_Input.m_Direction;
	Out.m_Jump=Plan.m_Input.m_Jump;
	Out.m_Hook=Plan.m_Input.m_Hook;
	if(Out.m_Hook){Out.m_TargetX=Plan.m_Input.m_TargetX;Out.m_TargetY=Plan.m_Input.m_TargetY;}
}
static bool Apply(CGameClient *G,CNetObj_PlayerInput &Out)
{
	if(!Enabled || !RunnerUnlocked){if(Plan.m_Id>=0)Stop("Остановлен");return false;}
	const int Id=G->m_Snap.m_LocalClientId, Slot=g_Config.m_ClDummy;
	if(Out.m_Direction || Out.m_Jump || Out.m_Hook || (Out.m_Fire&1))
	{Stop("Ручное управление");return false;}
	if(Id<0 || G->Client()->State()!=IClient::STATE_ONLINE || !G->m_Snap.m_pLocalCharacter ||
		G->m_Snap.m_SpecInfo.m_Active || G->m_aClients[Id].m_Paused || G->IsWorldPaused() ||
		!(Out.m_PlayerFlags&PLAYERFLAG_PLAYING) || !g_Config.m_ClPredict || G->m_FastPractice.Enabled())
	{Plan.m_Valid=false;return false;}
	auto &World=G->m_RegularPredictedWorld;
	auto *Chr=World.GetCharacterById(Id);
	const int Tick=World.GameTick();
	if(!Chr || FluffyAvoid::Frozen(Chr) || absolute(Tick-G->Client()->PredGameTick(Slot))>3)
	{Plan.m_Valid=false;return false;}
	if(Plan.m_Id>=0 && (Plan.m_Id!=Id || Plan.m_Slot!=Slot || Tick<Plan.m_Tick))
	{Stop("Игрок изменился");return false;}
	Plan.m_Id=Id;Plan.m_Slot=Slot;
	if(Tick!=Plan.m_Tick)
	{
		Plan.m_Tick=Tick;
		auto *C=World.Collision();
		const vec2 Pos=Chr->Core()->m_Pos;
		const unsigned Hash=ReadBeams(G,World,Chr->Team());
		if(Plan.m_Pending.valid())
		{
			if(Plan.m_Pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
			Plan.m_Cost=Plan.m_Pending.get();
		}
		if(Plan.m_Started && Touches(C,Pos,TILE_FINISH)){Stop("Финиш");return false;}
		if(!Plan.m_Started && Touches(C,Pos,TILE_START)){Plan.m_Started=true;Plan.m_Cost.clear();Plan.m_Detours.clear();}
		if(Plan.m_Cost.empty() || Hash!=Plan.m_Signature || C->GetWidth()!=Plan.m_Width || C->GetHeight()!=Plan.m_Height)
		{
			Plan.m_Valid=false;
			Build(World,Chr->Team(),Hash);
			return false;
		}
		Decide(World,Chr,Out);
	}
	if(!Plan.m_Valid)return false;
	Mirror(Slot,Out);
	return true;
}
}
