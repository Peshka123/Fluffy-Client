#pragma once
#include <game/client/prediction/entities/character.h>
#include <game/client/prediction/gameworld.h>
#include <memory>

namespace FluffyAvoid
{
struct CRescue
{
	int Owner=-1, Slot=-1, Tick=-1;
	bool Released=false, AssistMode=false;
	int Steer=0, Manual=0;
	bool Override=false, Dirty=true;
	CNetObj_PlayerInput Last{};
	bool Catch=false;
	int PulseEnd=-1, LaunchTick=-1, ManualTick=-100, DetachTick=-1;
	vec2 Aim{};
};
static CRescue Rescue;
static std::unique_ptr<CGameWorld> Probe;
static void Reset()
{
	Rescue={};
	Probe.reset();
}

static bool Enabled() { return FluffyRun::Authorized && !FluffyRun::Enabled && (g_Config.m_FcHookAssist || g_Config.m_FcAvoidFreeze); }
static bool MaxProtection()
{
	return g_Config.m_FcHookAssist && g_Config.m_FcAutoHook &&
		g_Config.m_FcHookPixels==64 && g_Config.m_FcHookTicks==60 && g_Config.m_FcAutoHookPixel==640;
}
static bool CanSteer() { return g_Config.m_FcHookAssist ? MaxProtection() : g_Config.m_FcAvoidAd; }
static bool AutoEnabled() { return g_Config.m_FcHookAssist ? g_Config.m_FcAutoHook : g_Config.m_FcRescueHook; }
static bool Blocked(CGameClient *G, int Slot)
{
	return Enabled() && Rescue.Released && Rescue.Slot==Slot &&
		Rescue.Owner==G->m_Snap.m_LocalClientId;
}

static void PredictDirection(CGameClient *G, int Slot, CNetObj_PlayerInput &Input)
{
	if(Enabled() && CanSteer() && Rescue.Override &&
		Rescue.Slot==Slot && Rescue.Owner==G->m_Snap.m_LocalClientId &&
		Rescue.Manual==Input.m_Direction && Rescue.Tick==G->m_RegularPredictedWorld.GameTick())
		Input.m_Direction=Rescue.Steer;
}

static bool Frozen(const CCharacter *Chr)
{
	const auto *Core=Chr->Core();
	return Chr->m_FreezeTime>0 || Core->m_DeepFrozen || Core->m_LiveFrozen || Core->m_IsInFreeze;
}

// The predicted character can update its freeze flag before the final
// movement step. Also check the new center and the server's death samples.
static bool UnsafeEnd(CCollision *Collision,vec2 Pos)
{
	const int Index=Collision->GetPureMapIndex(Pos);
	for(int Tile:{Collision->GetTileIndex(Index),Collision->GetFrontTileIndex(Index)})
		if(Tile==TILE_FREEZE || Tile==TILE_DFREEZE || Tile==TILE_LFREEZE || Tile==TILE_DEATH)
			return true;
	for(int X:{-1,1})for(int Y:{-1,1})
	{
		const vec2 P=Pos+vec2(X,Y)*(28.f/3.f);
		if(Collision->GetCollisionAt(P.x,P.y)==TILE_DEATH || Collision->GetFrontCollisionAt(P.x,P.y)==TILE_DEATH)
			return true;
	}
	return false;
}

// Never commit the probe or feed its events back into the live prediction.
enum class EForecast { CLEAR, HAZARD, UNKNOWN };
// Measure to the tile actually crossed, not the opposite wall of a narrow gap.
struct CFreezeTarget
{
	vec2 Center{};
	float Closest=1e9f;
	float Gap(vec2 P) const
	{
		return length(vec2(std::max(0.f,absolute(P.x-Center.x)-16.f),
			std::max(0.f,absolute(P.y-Center.y)-16.f)));
	}
};
static EForecast Forecast(CGameWorld &Source,int Id,CNetObj_PlayerInput Input,int Steps,int ReleaseAfter=-1,int *pImpact=nullptr,int BrakeAfter=-1,vec2 *pAnchor=nullptr,bool RequireTerrain=false,CFreezeTarget *pTarget=nullptr,bool Rehook=false)
{
	if(!Probe)Probe=std::make_unique<CGameWorld>();
	Probe->CopyWorldClean(&Source);
	Probe->m_WorldConfig.m_PredictFreeze=1;
	Probe->m_WorldConfig.m_PredictTiles=true;
	bool Attached=false;
	for(int I=0;I<Steps;++I)
	{
		auto *Chr=Probe->GetCharacterById(Id);
		if(!Chr)return EForecast::UNKNOWN;
		if(I==ReleaseAfter)Input.m_Hook=0;
		if(Rehook && I==1)Input.m_Hook=1;
		if(I==BrakeAfter)Input.m_Direction=0;
		Chr->OnDirectInput(&Input);
		++Probe->m_GameTick;
		Chr->OnPredictedInput(&Input);
		Probe->Tick();
		Chr=Probe->GetCharacterById(Id);
		if(!Chr)return EForecast::UNKNOWN;
		if(RequireTerrain)
		{
			if(Chr->Core()->HookedPlayer()>=0)return EForecast::UNKNOWN;
			Attached|=Chr->Core()->m_HookState==HOOK_GRABBED;
		}
		if(pAnchor && Chr->Core()->m_HookState==HOOK_GRABBED)
		{
			*pAnchor=Chr->Core()->m_HookPos;
			pAnchor=nullptr;
		}
		if(pTarget)pTarget->Closest=std::min(pTarget->Closest,pTarget->Gap(Chr->Core()->m_Pos));
		if(Frozen(Chr) || UnsafeEnd(Source.Collision(),Chr->Core()->m_Pos))
		{
			if(pImpact)*pImpact=I+1;
			return EForecast::HAZARD;
		}
	}
	return RequireTerrain && !Attached ? EForecast::UNKNOWN : EForecast::CLEAR;
}

static void MirrorCatch(CGameClient *G,int Slot,CNetObj_PlayerInput &Input)
{
	const auto &S=Rescue;
	if(!S.Catch || !Enabled() || !AutoEnabled() ||
		Slot!=S.Slot || S.Owner!=G->m_Snap.m_LocalClientId || Input.m_Hook || (Input.m_Fire&1))return;
	Input.m_Hook=1;
	// Only the launch packet needs a different aim. Never move the physical cursor.
	if(S.Tick==S.LaunchTick)
	{
		Input.m_TargetX=round_to_int(S.Aim.x);
		Input.m_TargetY=round_to_int(S.Aim.y);
	}
}

static void TryCatch(CGameClient *G,CGameWorld &World,const CCharacterCore *Core,CNetObj_PlayerInput &Out,int Impact)
{
	auto &S=Rescue;
	const vec2 Aim(float(Out.m_TargetX),float(Out.m_TargetY));
	const vec2 Look=length(Aim)>0.f?normalize(Aim):vec2(0,-1);
	// Search upwards, preferring anchors close to the cursor and above the tee.
	CNetObj_PlayerInput Pulse{};
	int PulseTicks=0;
	struct CChoice { float Score; vec2 Dir; };
	CChoice Choices[16];
	int Count=0;
	for(int I=-6;I<=6;++I)
	{
		const float Angle=I*.225f;
		const vec2 Dir(sinf(Angle),-cosf(Angle));
		vec2 Hit;
		int Tele=0;
		if(G->Collision()->IntersectLineTeleHook(Core->m_Pos,Core->m_Pos+Dir*float(Core->m_Tuning.m_HookLength),&Hit,nullptr,&Tele)!=TILE_SOLID || Tele)continue;
		if(Hit.y>=Core->m_Pos.y-20.f)continue;
		Choices[Count++]={dot(Dir,Look)*.15f-Dir.y*1.8f-absolute(Dir.x)*.6f-distance(Core->m_Pos,Hit)/600.f,Dir};
	}
	std::sort(Choices,Choices+Count,[](const CChoice &A,const CChoice &B){return A.Score>B.Score;});
	for(int I=0;I<Count;++I)
	{
		auto Candidate=Out;
		Candidate.m_Hook=1;
		Candidate.m_TargetX=round_to_int(Choices[I].Dir.x*300.f);
		Candidate.m_TargetY=round_to_int(Choices[I].Dir.y*300.f);
		// Check the full swing, including momentum after the hook catches.
		if(Forecast(World,S.Owner,Candidate,48,-1,nullptr,-1,nullptr,true)!=EForecast::CLEAR)
		{
			// A safe anchor can be missed if the held direction adds too much speed.
			// In a freeze-lined shaft, holding to the ceiling can be fatal.
			// Keep a verified short lift as a fallback behind stable anchors.
			if(!PulseTicks && Impact<=18 && Choices[I].Dir.y<-.8f)
			{
				for(int N : {7,8,6,9,5,10,4,11,12})
				{
					if(Forecast(World,S.Owner,Candidate,22,N,nullptr,-1,nullptr,true)!=EForecast::CLEAR)continue;
					auto *End=Probe->GetCharacterById(S.Owner);
					if(!End || End->Core()->m_Pos.y>Core->m_Pos.y+8.f)continue;
					Pulse=Candidate;
					PulseTicks=N;
					break;
				}
			}
			if(PulseTicks && Pulse.m_TargetX==0)break;
			if(!CanSteer() || !Out.m_Direction)continue;
			Candidate.m_Direction=0;
			if(Forecast(World,S.Owner,Candidate,48,-1,nullptr,-1,nullptr,true)!=EForecast::CLEAR)continue;
		}
		if(Candidate.m_Direction)
		{
			auto Neutral=Candidate;
			Neutral.m_Direction=0;
			if(Forecast(World,S.Owner,Neutral,30,-1,nullptr,-1,nullptr,true)!=EForecast::CLEAR)continue;
		}
		S.Override=Candidate.m_Direction!=Out.m_Direction;
		S.Manual=Out.m_Direction;
		S.Steer=Candidate.m_Direction;
		S.PulseEnd=-1;
		S.Catch=true;
		S.LaunchTick=S.Tick;
		S.Aim=Choices[I].Dir*300.f;
		Out=Candidate;
		if(g_Config.m_Debug)dbg_msg("avoid-freeze","catch tick=%d impact=%d",S.Tick,Impact);
		return;
	}
	if(PulseTicks)
	{
		S.Catch=true;
		S.LaunchTick=S.Tick;
		S.PulseEnd=S.Tick+PulseTicks;
		S.Aim=vec2(Pulse.m_TargetX,Pulse.m_TargetY);
		Out=Pulse;
	}

}

// Only commit the first tick of a verified braking path. Recompute from
// the real world on the next tick, including any manual direction change.
static void EmergencyBrake(CGameWorld &World,const CCharacterCore *Core,CNetObj_PlayerInput &Out,int Impact)
{
	if(!MaxProtection())return;
	const int Window=std::clamp(7+int(length(Core->m_Vel)),12,24);
	if(Impact>Window)return;
	auto &S=Rescue;
	const int Brake=Core->m_Vel.x>0.f?-1:1;
	const int Horizon=Window+8;
	int Best=Impact;
	auto Choice=Out;
	bool Launch=false;
	// In a winding corridor all fixed directions can hit a second wall.
	// Rank by safe time, then re-plan after one tick instead of giving up.
	auto Consider=[&](CNetObj_PlayerInput Test,int Pulse,bool NewHook){
		int Hit=0;
		const auto Result=Forecast(World,S.Owner,Test,Horizon,-1,&Hit,Pulse,nullptr,NewHook);
		if(Result==EForecast::UNKNOWN)return;
		const int Life=Result==EForecast::CLEAR?Horizon:Hit-1;
		if(Life<=Best)return;
		Best=Life;
		Choice=Test;
		Launch=NewHook;
	};
	for(int Release=0;Release<=(Out.m_Hook?1:0) && Best<Horizon;++Release)
	{
		for(int Direction:{0,Brake,-Brake})
		{
			if(Direction==Out.m_Direction && !Release)continue;
			auto Test=Out;
			Test.m_Direction=Direction;
			if(Release)Test.m_Hook=0;
			for(int Pulse:{Horizon,3,7})
			{
				Consider(Test,Pulse,false);
				if(!Direction || Best==Horizon)break;
			}
			if(Best==Horizon)break;
		}
	}
	// A side anchor can pull the tee away from a corner even on ascent.
	if(Best<Impact+6 && Core->m_HookState==HOOK_IDLE && !Out.m_Hook &&
		!(Out.m_Fire&1) && S.Tick>S.ManualTick && S.Tick>S.DetachTick)
	{
		for(int I:{0,1,-1,2,-2,3,-3,4,-4,5,-5,6})
		{
			const float Angle=I*.52359878f;
			const vec2 Dir(sinf(Angle),-cosf(Angle));
			vec2 Hit;
			int Tele=0;
			if(World.Collision()->IntersectLineTeleHook(Core->m_Pos,Core->m_Pos+Dir*float(Core->m_Tuning.m_HookLength),&Hit,nullptr,&Tele)!=TILE_SOLID || Tele)continue;
			auto Test=Out;
			Test.m_Hook=1;
			Test.m_TargetX=round_to_int(Dir.x*300.f);
			Test.m_TargetY=round_to_int(Dir.y*300.f);
			for(int D:{Out.m_Direction,Brake,-Brake})
			{
				Test.m_Direction=D;
				Consider(Test,Horizon,true);
				if(Best==Horizon)break;
			}
			if(Best==Horizon)break;
		}
	}
	if(Best<=Impact)return;
	S.Override=Choice.m_Direction!=Out.m_Direction;
	S.Steer=Choice.m_Direction;
	if(Out.m_Hook && !Choice.m_Hook)S.Released=true;
	if(Launch)
	{
		S.Catch=true;
		S.LaunchTick=S.Tick;
		S.PulseEnd=-1;
		S.Aim=vec2(Choice.m_TargetX,Choice.m_TargetY);
	}
	Out=Choice;
}

static void Assist(CGameClient *G,CGameWorld &World,const CCharacterCore *Core,CNetObj_PlayerInput &Out,bool CanCatch)
{
	auto &S=Rescue;
	const bool Max=MaxProtection();
	if(!Out.m_Hook && !CanCatch && (!Max || (!Out.m_Direction && !Out.m_Jump && length(Core->m_Vel)<.1f)))return;
	const int Steps=std::max(1,g_Config.m_FcHookTicks);
	int Impact=0;
	if(Forecast(World,S.Owner,Out,Steps,-1,&Impact)!=EForecast::HAZARD)return;
	auto *Hit=Probe->GetCharacterById(S.Owner);
	if(!Hit)return;
	auto *Map=World.Collision();
	const int Index=Map->GetPureMapIndex(Hit->Core()->m_Pos);
	if(Index<0 || Map->GetWidth()<=0)return;
	auto IsFreeze=[](int Tile){return Tile==TILE_FREEZE || Tile==TILE_DFREEZE || Tile==TILE_LFREEZE;};
	if(!Max && !IsFreeze(Map->GetTileIndex(Index)) && !IsFreeze(Map->GetFrontTileIndex(Index)))return;
	// A missed hook stays retracted until a release packet. Re-arm the
	// rescue search instead of holding a spent hook into the next tile.
	if(Max && Out.m_Hook && Core->m_HookState==HOOK_RETRACTED && Impact<=18 && !(Out.m_Fire&1))
	{
		S.Released=true;
		Out.m_Hook=0;
		EmergencyBrake(World,Core,Out,Impact);
		return;
	}
	CFreezeTarget Now;
	Now.Center=vec2((Index%Map->GetWidth())*32+16,(Index/Map->GetWidth())*32+16);
	const float Gap=Now.Gap(Core->m_Pos);
	if(!Out.m_Hook)
	{
		// Allow for flight time and momentum before reaching the configured radius.
		const float FallSpeed=std::max(0.f,Core->m_Vel.y);
		const int Lead=Max ? std::clamp(6+int(FallSpeed*.85f),7,22) :
			std::clamp(3+int(FallSpeed*.65f),4,16);
		const bool Emergency=Impact<=Lead && (Max || (FallSpeed>=6.f && g_Config.m_FcAutoHookPixel>0));
		if(CanCatch && ((Gap<=g_Config.m_FcAutoHookPixel*.1f && Gap>0.f) || Emergency))
			TryCatch(G,World,Core,Out,Impact);
		if(!S.Catch)EmergencyBrake(World,Core,Out,Impact);
		return;
	}
	// Re-evaluate on every input edge. Never cancel a hook if release
	// leads to another hazard or if waiting yields a closer safe pass.
	CFreezeTarget Later=Now;
	if(Forecast(World,S.Owner,Out,Steps,0,nullptr,-1,nullptr,false,&Now)!=EForecast::CLEAR)
	{
		// A later, unrelated fall must not veto an immediately life-saving release.
		const int Short=std::min(Steps,Impact+6);
		if(Impact<=12 && Forecast(World,S.Owner,Out,Short,0)==EForecast::CLEAR &&
			Forecast(World,S.Owner,Out,Short,1)==EForecast::HAZARD)
		{
			S.Released=true;
			Out.m_Hook=0;
		}
		else EmergencyBrake(World,Core,Out,Impact);
		return;
	}
	const auto Next=Forecast(World,S.Owner,Out,Steps,1,nullptr,-1,nullptr,false,&Later);
	if(Next==EForecast::UNKNOWN)return;
	const float Target=float(g_Config.m_FcHookPixels);
	if(Next==EForecast::CLEAR && (Later.Closest>=Now.Closest ||
		absolute(Later.Closest-Target)<=absolute(Now.Closest-Target)))return;
	S.Released=true;
	Out.m_Hook=0;
}

static void Apply(CGameClient *G,CNetObj_PlayerInput &Out)
{
	const int Id=G->m_Snap.m_LocalClientId;
	if(!Enabled() || Id<0 || !G->m_Snap.m_pLocalCharacter ||
		G->Client()->State()!=IClient::STATE_ONLINE || !(Out.m_PlayerFlags&PLAYERFLAG_PLAYING) ||
		G->m_Snap.m_SpecInfo.m_Active || G->m_aClients[Id].m_Paused || G->IsWorldPaused() ||
		G->m_FastPractice.Enabled() || !g_Config.m_ClPredict)
	{
		if(Probe)Reset();
		Rescue={};
		return;
	}
	const bool Manual=Out.m_Hook!=0 && !(g_Config.m_FcHookAssist && Blocked(G,g_Config.m_ClDummy));
	// Keep a cancelled press suppressed even across prediction gaps.
	if(Blocked(G,g_Config.m_ClDummy) && Out.m_Hook)Out.m_Hook=0;
	// Delmy renders extra ticks. Simulate from the regular tick so the same
	// physical input has the same rescue deadline regardless of visual offset.
	auto &World=G->m_RegularPredictedWorld;
	auto *Chr=World.GetCharacterById(Id);
	const int Tick=World.GameTick();
	if(!Chr || Frozen(Chr) || Chr->Core()->m_Super || Chr->Core()->m_Invincible ||
		absolute(Tick-G->Client()->PredGameTick(g_Config.m_ClDummy))>3)
	{
		// A stale snapshot must not re-arm an already cancelled physical press.
		Rescue.Catch=false;
		Rescue.Override=false;
		Rescue.Dirty=true;
		return;
	}
	auto &S=Rescue;
	if(S.AssistMode!=bool(g_Config.m_FcHookAssist)||S.Owner!=Id||S.Slot!=g_Config.m_ClDummy||Tick<S.Tick||Tick>S.Tick+5)
	{
		const bool Suppress=Blocked(G,g_Config.m_ClDummy);
		S={};S.AssistMode=g_Config.m_FcHookAssist;S.Owner=Id;S.Slot=g_Config.m_ClDummy;S.Released=Suppress;
	}
	const auto *Core=Chr->Core();
	const bool Shooting=(Out.m_Fire&1) || Out.m_Fire!=S.Last.m_Fire;
	if(Manual || Shooting)S.ManualTick=Tick;
	if(Manual && S.DetachTick==Tick){Out.m_Hook=0;return;}
	if(S.Catch)
	{
		// A manual re-hook requires an idle tick. Keep the existing rescue
		// only while that gap is dangerous and the current anchor is safer.
		bool TakeOver=Manual;
		if(Manual && MaxProtection() && !Shooting && Core->HookedPlayer()<0 &&
			(Core->m_HookState==HOOK_FLYING || Core->m_HookState==HOOK_GRABBED))
		{
			auto Detached=Out;
			Detached.m_Hook=0;
			int Deadline=0;
			if(Forecast(World,Id,Detached,16,-1,&Deadline,-1,nullptr,false,nullptr,true)==EForecast::HAZARD)
			{
				auto Held=Out;
				int Best=Deadline;
				for(int D:{Out.m_Direction,0,-1,1})
				{
					Held.m_Direction=D;
					int Hit=0;
					const auto Result=Forecast(World,Id,Held,20,-1,&Hit);
					if(Result==EForecast::UNKNOWN)continue;
					const int Life=Result==EForecast::CLEAR?21:Hit;
					if(Life<=Best)continue;
					Best=Life;
					TakeOver=false;
					Out.m_Hook=0;
					S.Override=D!=Out.m_Direction;
					S.Manual=Out.m_Direction;
					S.Steer=D;
					if(Best==21)break;
				}
			}
		}
		// A new manual hook needs one release tick to detach from our anchor.
		const bool Cancel=(S.PulseEnd>=0 && Tick>=S.PulseEnd) || TakeOver || Shooting || !AutoEnabled() || Core->HookedPlayer()>=0 ||
			Core->m_HookState==HOOK_RETRACTED || (Tick>S.LaunchTick+4 && Core->m_HookState==HOOK_IDLE);
		const bool Recheck=Tick!=S.Tick || S.Dirty || S.Last.m_Direction!=Out.m_Direction || S.Last.m_Jump!=Out.m_Jump;
		bool Safe=!Manual && !Cancel && Recheck && Core->m_HookState==HOOK_GRABBED &&
			(Chr->IsGrounded() || (Tick%4==0 && Core->m_Vel.y>=-1.f)) &&
			Forecast(World,Id,Out,48)==EForecast::CLEAR;
		if(!Manual && S.PulseEnd<0 && !Cancel && !Safe && Recheck && Core->m_HookState!=HOOK_IDLE)
		{
			auto Held=Out;
			Held.m_Hook=1;
			S.Manual=Out.m_Direction;
			S.Override=false;
			if(Forecast(World,Id,Held,24)==EForecast::HAZARD)
			{
				Safe=Forecast(World,Id,Out,36)==EForecast::CLEAR;
				if(!Safe && CanSteer())
				{
					const int Brake=Core->m_Vel.x>0.f?-1:1;
					for(int Mode:{1,0})
					{
						for(int Direction:{0,Brake,-Brake})
						{
							if(Direction==S.Manual)continue;
							auto Test=Out;
							Test.m_Hook=Mode;
							Test.m_Direction=Direction;
							if(Forecast(World,Id,Test,36)!=EForecast::CLEAR)continue;
							Safe=!Mode;
							S.Override=true;
							S.Steer=Direction;
							break;
						}
						if(S.Override)break;
					}
				}
			}
		}
		else if(Cancel || Safe)S.Override=false;
		S.Tick=Tick;
		S.Last=Out;
		S.Dirty=false;
		if(S.Override && CanSteer() && S.Manual==Out.m_Direction)Out.m_Direction=S.Steer;
		if(Cancel || Safe)
		{
			S.Catch=false;
			S.DetachTick=Tick;
			S.Dirty=true;
			if(g_Config.m_Debug)dbg_msg("avoid-freeze","detach tick=%d manual=%d shot=%d safe=%d",Tick,Manual,Shooting,Safe);
			Out.m_Hook=0;
		}
		else MirrorCatch(G,S.Slot,Out);
		return;
	}
	const bool Fresh=S.Tick!=Tick || S.Dirty || S.Last.m_Hook!=Out.m_Hook ||
		S.Last.m_Direction!=Out.m_Direction || S.Last.m_Jump!=Out.m_Jump ||
		S.Last.m_Fire!=Out.m_Fire || (Out.m_Hook && (S.Last.m_TargetX!=Out.m_TargetX || S.Last.m_TargetY!=Out.m_TargetY));
	if(!Fresh)
	{
		PredictDirection(G,g_Config.m_ClDummy,Out);
		return;
	}
	S.Tick=Tick;
	S.Last=Out;
	S.Dirty=false;
	S.Override=false;
	const int Previous=S.Steer;
	S.Steer=0;
	S.Manual=Out.m_Direction;
	const bool CanCatch=AutoEnabled() && !Manual && !Shooting && Tick>S.ManualTick &&
		Core->m_HookState==HOOK_IDLE && Core->m_Vel.y>1.f && !Chr->IsGrounded();
	if(g_Config.m_FcHookAssist)
	{
		Assist(G,World,Core,Out,CanCatch);
		return;
	}
	const bool Hook=Out.m_Hook!=0;
	const bool Ad=CanSteer() && !Out.m_Hook;
	if(!Hook && !Ad && !CanCatch)return;
	// Standing still on safe ground should cost no extra simulation.
	if(!Hook && !Out.m_Direction && !Out.m_Jump && Core->m_Vel.x==0.f &&
		Core->m_Vel.y==0.f && Chr->IsGrounded())return;
	const int Margin=std::clamp(4+int(length(Core->m_Vel)*.35f),4,10);
	// Begin braking earlier at speed, without extending the catch trigger
	// for a slow fall or interfering with a safe approach to a solid wall.
	const int BrakeWindow=std::clamp(12+int(std::max(0.f,absolute(Core->m_Vel.x)-4.f)*.95f),12,32);
	const int Horizon=Hook?std::max(20+Margin,BrakeWindow):(CanCatch?std::max(18,BrakeWindow):BrakeWindow);
	int Impact=0;
	vec2 Anchor=Core->m_HookState==HOOK_GRABBED ? Core->m_HookPos : Core->m_Pos;
	if(Forecast(World,Id,Out,Horizon,-1,&Impact,-1,&Anchor)!=EForecast::HAZARD)return;
	const int Coast=Horizon+10;
	if(Hook)
	{
		// Follow the simulated contact point, including ledges and short re-hooks.
		const vec2 Pull=Anchor-Core->m_Pos;
		const bool Climbing=Pull.y<0.f && -Pull.y>=absolute(Pull.x)*.5f;
		const bool Launch=Core->m_HookState==HOOK_IDLE;
		const int Delay=(Climbing||Launch)?1:2;
		if(Forecast(World,Id,Out,Coast,Delay)==EForecast::CLEAR)return;
		if(Forecast(World,Id,Out,Coast,0)==EForecast::CLEAR)
		{
			S.Released=true;
			Out.m_Hook=0;
			if(g_Config.m_Debug)dbg_msg("avoid-freeze","release tick=%d impact=%d",Tick,Impact);
			return;
		}
	}
	if(Impact>BrakeWindow && !CanCatch)return;
	if(!CanSteer())
	{
		if(CanCatch && Impact<=18)TryCatch(G,World,Core,Out,Impact);
		return;
	}
	// Preserve deliberate movement until braking is actually needed.
	if(!Hook && Out.m_Direction && Impact>3 && Chr->IsGrounded() &&
		Forecast(World,Id,Out,BrakeWindow+10,-1,nullptr,2)==EForecast::CLEAR)return;
	const int Preferred=Previous ? Previous : (Core->m_Vel.x>0.f ? -1 : 1);
	// A neutral command can be the only safe choice between two adjacent hazards.
	// Short counter-steering pulses let the tee brake without crossing the gap.
	for(int Release=0;Release<=(Hook?1:0);++Release)
	{
		for(int Pulse : {0,1,3,6,12,BrakeWindow+10})
		{
			for(int Dir : {Preferred,-Preferred})
			{
				if(!Pulse && Dir!=Preferred)continue;
				auto Candidate=Out;
				Candidate.m_Direction=Pulse?Dir:0;
				if(Release)Candidate.m_Hook=0;
				if(Candidate.m_Direction==Out.m_Direction)continue;
				if(Forecast(World,Id,Candidate,BrakeWindow+10,-1,nullptr,Pulse)!=EForecast::CLEAR)continue;
				S.Override=true;
				S.Steer=Candidate.m_Direction;
				if(Release)S.Released=true;
				Out=Candidate;
				if(g_Config.m_Debug && Previous!=S.Steer)dbg_msg("avoid-freeze","steer=%d tick=%d impact=%d",S.Steer,Tick,Impact);
				return;
			}
		}
	}
	if(CanCatch && Impact<=18)TryCatch(G,World,Core,Out,Impact);
}
}
