#pragma once
#include "freeze_hazards.h"
#include <cmath>
#include <cstdint>
#include <future>
#include <limits>
#include <stdexcept>
#include <system_error>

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
using CRouteCost = uint64_t;
constexpr CRouteCost UNREACHABLE = std::numeric_limits<CRouteCost>::max();
// Only for coarse routing. A route through ordinary freeze still has to
// pass the local physics check before the tee can enter it.
constexpr unsigned FREEZE_DELAY = 10000000;
constexpr double NO_ROUTE = std::numeric_limits<double>::infinity();
extern "C" bool fluffy_route(const CCell *, int, int, CRouteCost *);
struct CPlan : CHazards
{
	int m_Id=-1, m_Slot=-1, m_Tick=-1, m_Width=0, m_Height=0;
	bool m_Started=false, m_Valid=false, m_PendingFinish=false;
	unsigned m_Signature=0;
	std::vector<CRouteCost> m_Cost;

	struct CStep
	{
		CNetObj_PlayerInput m_Input{};
		vec2 m_From{}, m_Vel{};
		int m_HookState=0, m_Jumped=0;
	};
	std::vector<CStep> m_Path;
	int m_Next=0, m_PathTick=-1;
	int m_LastProgress=-1;
	double m_BestRemaining=NO_ROUTE;
	std::future<std::vector<CRouteCost>> m_Pending;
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
static bool Touches(CCollision *C,vec2 Pos,int Tile)
{
	for(int x:{-1,0,1})for(int y:{-1,0,1})
	{
		const int i=C->GetPureMapIndex(Pos+vec2(x,y)*(28.f/3.f));
		if(C->GetTileIndex(i)==Tile || C->GetFrontTileIndex(i)==Tile)return true;
	}
	return false;
}
static bool OrdinaryFreeze(CCollision *C, int Index)
{
	return C->GetTileIndex(Index) == TILE_FREEZE || C->GetFrontTileIndex(Index) == TILE_FREEZE;
}

// The route plan is discarded on manual input. Race progress belongs to
// the current life and must survive stopping and restarting the planner.
static int s_aStartedBy[NUM_DUMMIES] = {-1, -1};
static void ObserveRace(CGameClient *G, int Slot, int Id)
{
	if(Id < 0 || !G->m_Snap.m_pLocalCharacter || G->m_Snap.m_SpecInfo.m_Active ||
		G->m_aClients[Id].m_Paused || G->Client()->State() != IClient::STATE_ONLINE)
		return;
	const auto *pInfo = G->m_Snap.m_pGameInfoObj;
	const auto *pLocal = G->m_Snap.m_pLocalCharacter;
	if((pInfo && (pInfo->m_GameStateFlags & GAMESTATEFLAG_RACETIME)) ||
		Touches(G->Collision(), vec2(pLocal->m_X, pLocal->m_Y), TILE_START))
		s_aStartedBy[Slot] = Id;
	else if(s_aStartedBy[Slot] != Id)
		s_aStartedBy[Slot] = -1;
}

static void Build(CGameWorld &World,int Team,unsigned Hash)
{
	auto *C=World.Collision();
	const int W=C->GetWidth(),H=C->GetHeight();
	// Use the collision layer's index range instead of a separate map-size cap.
	if(W <= 0 || H <= 0 || W > std::numeric_limits<int>::max() / H)
	{
		Stop("Некорректные размеры карты");
		return;
	}
	const int Count = W * H;
	// Keep steering on the previous field during a door update, but
	// never follow an old target or index a field of a different size.
	if(W != Plan.m_Width || H != Plan.m_Height)
		std::vector<CRouteCost>().swap(Plan.m_Cost);
	std::vector<CCell> Cells(Count);
	bool Start=false,Finish=false;
	for(int i=0;i<Count;i++)
	{
		auto &Cell=Cells[i];
		const int T=C->GetTileIndex(i),F=C->GetFrontTileIndex(i);
		Cell.m_Blocked=T==TILE_SOLID || T==TILE_NOHOOK || (Hazard(T) && T!=TILE_FREEZE) ||
			(Hazard(F) && F!=TILE_FREEZE) || Closed(World,Team,i) ||
			C->IsCheckTeleport(i) || C->IsCheckEvilTeleport(i);
		if(Cell.m_Blocked)continue;
		if(T==TILE_FREEZE || F==TILE_FREEZE)Cell.m_Delay=FREEZE_DELAY;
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
	Plan.m_PendingFinish=Plan.m_Started;
	Plan.m_Path.clear();
	Plan.m_BestRemaining=NO_ROUTE;
	Plan.m_LastProgress=World.GameTick();
	Plan.m_Signature=Hash;
	Plan.m_Width=W;
	Plan.m_Height=H;
	Plan.m_Pending=std::async(std::launch::async,[W,H,Map=std::move(Cells)](){
		std::vector<CRouteCost> Cost(Map.size());
		if(!fluffy_route(Map.data(),W,H,Cost.data()))
			return std::vector<CRouteCost>{};
		return Cost;
	});
	Status="Расчёт маршрута";
}
static double Remaining(CCollision *C,vec2 P,vec2 &Dir, int *pNext=nullptr)
{
	const int Index=C->GetPureMapIndex(P);
	const int W=Plan.m_Width;
	const CRouteCost Base=Plan.m_Cost[Index];
	double Best=NO_ROUTE;
	Dir=vec2(0,0);
	for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)
	{
		const int X=Index%W+x,Y=Index/W+y;
		if(X<0 || X>=W || Y<0 || Y>=Plan.m_Height)continue;
		const int j=Y*W+X;
		CRouteCost Cost=Plan.m_Cost[j];
		if(Cost==UNREACHABLE)continue;
		if(OrdinaryFreeze(C,j))Cost+=FREEZE_DELAY;
		if(Cost>=Base && Base!=0)continue;
		if(x && y && (Plan.m_Cost[Index+x]==UNREACHABLE || Plan.m_Cost[Index+y*W]==UNREACHABLE ||
			OrdinaryFreeze(C,Index+x) || OrdinaryFreeze(C,Index+y*W)))continue;
		const vec2 D=C->GetPos(j)-P;
		const double V=static_cast<double>(Cost)*.32+length(D);
		if(V<Best){Best=V;Dir=normalize(D);if(pNext)*pNext=j;}
	}
	return Best;
}
static bool Threat(CGameWorld &W,int Id,int Team,vec2 Pos,int Step)
{
	for(const auto &Shot:Plan.m_Shots[Step])
		if(SegmentDistance(Pos,Shot.first,Shot.second)<32.f)return true;
	for(const auto &B:Plan.m_Beams)
		if(SegmentDistance(Pos,B.m_A,B.m_B)<(B.m_Door?14.f:29.f))return true;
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
// The fast core simulator cannot model teleports or freeze -> unfreeze.
// Only let a short full-world simulation take over when the next route
// segment actually requires one of those transitions.
static bool TryTransition(CGameWorld &World, CCharacter *Chr, const CNetObj_PlayerInput &Raw,
	vec2 Guide, double Initial)
{
	auto *C = World.Collision();
	const auto &Core = *Chr->Core();
	vec2 P = Core.m_Pos;
	int Entry = -1;
	for(int i = 0; i < 5; ++i)
	{
		vec2 Dir;
		int Next = -1;
		Remaining(C, P, Dir, &Next);
		if(Next < 0) return false;
		if(OrdinaryFreeze(C, Next) || C->IsTeleport(Next) || C->IsEvilTeleport(Next))
		{
			Entry = Next;
			break;
		}
		P = C->GetPos(Next);
	}
	if(Entry < 0) return false;
	if(!Plan.m_Probe) Plan.m_Probe = std::make_unique<CGameWorld>();
	auto &Sim = *Plan.m_Probe;
	const int Team = Chr->Team();
	const int Move = Guide.x > .08f ? 1 : Guide.x < -.08f ? -1 : 0;
	const bool Attached = Core.m_HookState == HOOK_GRABBED || Core.m_HookState == HOOK_FLYING;
	const int64_t Deadline = time_get_impl() + time_freq() / 500;
	for(int Option = 0; Option < 6; ++Option)
	{
		if(Option > 0 && time_get_impl() >= Deadline) break;
		if(Option % 2 && !Attached) continue;
		auto Input = Raw;
		Input.m_Direction = Option < 4 ? Move : 0;
		Input.m_Hook = Option % 2;
		Input.m_Jump = Option / 2 == 1;
		Sim.CopyWorldClean(&World);
		Sim.m_WorldConfig.m_PredictTiles = true;
		Sim.m_WorldConfig.m_PredictFreeze = 1;
		Sim.m_WorldConfig.m_PredictTeleports = true;
		vec2 Prev = Core.m_Pos;
		bool Entered = false, Thawed = false, Frozen = false;
		int SafeTicks = 0;
		for(int Step = 0; Step < 32; ++Step)
		{
			auto *Ch = Sim.GetCharacterById(Plan.m_Id);
			if(!Ch || Threat(Sim, Plan.m_Id, Team, Prev, Step)) break;
			Ch->OnDirectInput(&Input);
			++Sim.m_GameTick;
			Ch->OnPredictedInput(&Input);
			Sim.Tick();
			Ch = Sim.GetCharacterById(Plan.m_Id);
			if(!Ch || Ch->Core()->m_DeepFrozen || Ch->Core()->m_LiveFrozen) break;
			const vec2 Pos = Ch->Core()->m_Pos;
			const int At = C->GetPureMapIndex(Pos);
			const int From = C->GetPureMapIndex(Prev);
			if(Closed(Sim, Team, At) || C->IsCheckTeleport(At) || C->IsCheckEvilTeleport(At)) break;
			if(At == Entry || From == Entry) Entered = true;
			if(OrdinaryFreeze(C, At) || FluffyAvoid::Frozen(Ch))
			{
				if(!Entered) break;
				Frozen = true;
				SafeTicks = 0;
			}
			else
			{
				if(FluffyAvoid::UnsafeEnd(C, Pos)) break;
				if(C->GetTileIndex(At) == TILE_UNFREEZE || C->GetFrontTileIndex(At) == TILE_UNFREEZE)
					Thawed = true;
				if(Entered && (!Frozen || Thawed) && ++SafeTicks >= 3)
				{
					vec2 Next;
					if(Remaining(C, Pos, Next) + 8.0 >= Initial) break;
					Plan.m_Path.clear();
					Plan.m_Input = Input;
					Plan.m_Valid = true;
					Status = Plan.m_Started ? "К финишу" : "К старту";
					return true;
				}
			}
			Prev = Pos;
		}
	}
	return false;
}
#include "runner_search.h"
static void Decide(CGameWorld &World,CCharacter *Chr,const CNetObj_PlayerInput &Raw)
{
	auto *C=World.Collision();
	const auto *Core=Chr->Core();
	const int Team=Chr->Team(),Id=Plan.m_Id;
	const vec2 Origin=Core->m_Pos;
	vec2 Guide;
	const double Initial=Remaining(C,Origin,Guide);
	if(!std::isfinite(Initial))
	{
		Status = Plan.m_Pending.valid() ? "Обновление маршрута" : "Нет доступного пути";
		Plan.m_Valid=false;
		return;
	}
	if(Initial+8.f<Plan.m_BestRemaining)
	{
		Plan.m_BestRemaining=Initial;
		Plan.m_LastProgress=World.GameTick();
	}
	if(TryTransition(World,Chr,Raw,Guide,Initial))return;
	if(Search(World,Chr,Raw,Initial))return;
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
			const double Left=Remaining(C,P,Next);
			if(!std::isfinite(Left)){Score=-100000.f+1000.f*t;break;}
			const float Progress=static_cast<float>(Initial-Left);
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
static bool Apply(CGameClient *G,CNetObj_PlayerInput &Out) try
{
	const int Id=G->m_Snap.m_LocalClientId, Slot=g_Config.m_ClDummy;
	ObserveRace(G,Slot,Id);
	if(!Enabled || !RunnerUnlocked){if(Plan.m_Id>=0)Stop("Остановлен");return false;}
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
		const unsigned Hash=ReadBeams(Plan,Id,G,World,Chr->Team());
		// Record a start crossing even when a background solve is still running.
		if(!Plan.m_Started && (s_aStartedBy[Slot]==Id || Touches(C,Pos,TILE_START)))
		{
			Plan.m_Started=true;
			Plan.m_Cost.clear();
			Plan.m_Path.clear();
			Plan.m_Valid=false;
		}
		if(Plan.m_Started && Touches(C,Pos,TILE_FINISH)){Stop("Финиш");return false;}
		if(Plan.m_Pending.valid() && Plan.m_Pending.wait_for(std::chrono::seconds(0))==std::future_status::ready)
		{
			auto Cost=Plan.m_Pending.get();
			if(Cost.empty())
			{
				Stop("Недостаточно памяти для маршрута");
				return false;
			}
			if(Plan.m_PendingFinish==Plan.m_Started)
			{
				Plan.m_Cost=std::move(Cost);
				Plan.m_Path.clear();
				Plan.m_LastProgress=Tick;
				Plan.m_BestRemaining=NO_ROUTE;
			}
		}
		const bool Changed=C->GetWidth()!=Plan.m_Width || C->GetHeight()!=Plan.m_Height;
		if(!Plan.m_Pending.valid() && (Plan.m_Cost.empty() || Hash!=Plan.m_Signature || Changed))
			Build(World,Chr->Team(),Hash);
		if(Plan.m_Cost.empty() || C->GetWidth()!=Plan.m_Width || C->GetHeight()!=Plan.m_Height)
		{
			Plan.m_Valid=false;
			return false;
		}
		Decide(World,Chr,Out);
	}
	if(!Plan.m_Valid)return false;
	Mirror(Slot,Out);
	return true;
}
catch(const std::bad_alloc &)
{
	Stop("Недостаточно памяти для маршрута");
	return false;
}
catch(const std::length_error &)
{
	Stop("Размер карты не поддерживается движком");
	return false;
}
catch(const std::system_error &)
{
	Stop("Не удалось запустить расчёт маршрута");
	return false;
}
}
