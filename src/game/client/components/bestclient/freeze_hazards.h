#pragma once
#include <game/client/laser_data.h>
#include <game/client/projectile_data.h>
#include <array>
#include <game/client/prediction/entities/projectile.h>
#include <unordered_map>

namespace FluffyRun
{
struct CBeam { vec2 m_A, m_B; bool m_Door; };
struct CHazards
{
	std::vector<CBeam> m_Beams;
	std::array<std::vector<std::pair<vec2,vec2>>,96> m_Shots;
	struct CTrack { CProjectileData m_Shot; int m_Seen; };
	std::unordered_map<int,CTrack> m_Tracks;
};
static bool Active(CGameWorld &World,int Team,int Number)
{
	return Number<=0 || Number>=(int)World.Switchers().size() || Team<0 || Team>=NUM_DDRACE_TEAMS || World.Switchers()[Number].m_aStatus[Team];
}
static float SegmentDistance(vec2 P,vec2 A,vec2 B)
{
	const vec2 Delta=B-A;
	const float Den=dot(Delta,Delta);
	return distance(P,A+Delta*(Den>0.f?std::clamp(dot(P-A,Delta)/Den,0.f,1.f):0.f));
}
// When anti-ping weapons is off the prediction world omits server projectiles.
// Cache their swept paths once per tick, never once per candidate.
static void ObserveShot(CHazards &Cache, int Id, CGameClient *G, CGameWorld &World, const CProjectileData &Shot, int Team)
{
	if(Shot.m_Owner==Id || !Active(World,Team,Shot.m_SwitchNumber) ||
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
	vec2 Start=Shot.m_StartPos, Dir=Shot.m_StartVel;
	int Tick=Shot.m_Bouncing ? 0 : int(Age);
	vec2 A=CalcPos(Start,Dir,Curvature,Speed,Tick*Step);
	for(int i=Tick-int(Age);i<(int)Cache.m_Shots.size();++i)
	{
		vec2 B=CalcPos(Start,Dir,Curvature,Speed,(++Tick)*Step);
		if(!std::isfinite(length(B-A)) || length(B-A)>512.f)break;
		vec2 Hit,Before;
		const bool Wall=World.Collision()->IntersectLine(A,B,&Hit,&Before)!=0;
		if(i>=0)Cache.m_Shots[i].emplace_back(A,Wall?Hit:B);
		if(Wall)
		{
			if(!Shot.m_Bouncing)break;
			Start=Before-Dir*4.f;
			if(Shot.m_Bouncing==1)Dir.x=-Dir.x;
			else Dir.y=-Dir.y;
			if(absolute(Dir.x)<1e-6f)Dir.x=0;
			if(absolute(Dir.y)<1e-6f)Dir.y=0;
			Start+=Dir;
			Tick=0;
			B=Start;
		}
		A=B;
	}
}
static unsigned ReadBeams(CHazards &Cache, int Id, CGameClient *G,CGameWorld &World,int Team, bool FreezeOnly=false)
{
	Cache.m_Beams.clear();
	for(auto &Shots:Cache.m_Shots)Shots.clear();
	unsigned Hash=2166136261u;
	auto Mix=[&](int V){Hash=(Hash^unsigned(V))*16777619u;};
	Mix(Team);
	if(!FreezeOnly)
		for(int i=1;i<(int)World.Switchers().size();i++)Mix(Active(World,Team,i));
	for(const auto &Ent:G->SnapEntities())
	{
		const auto &Item=Ent.m_Item;
		if(Item.m_Type==NETOBJTYPE_PROJECTILE || Item.m_Type==NETOBJTYPE_DDRACEPROJECTILE || Item.m_Type==NETOBJTYPE_DDNETPROJECTILE)
		{
			const auto Shot=ExtractProjectileInfo(Item.m_Type,Item.m_pData,&World,Ent.m_pDataEx);
			if(FreezeOnly && !Shot.m_Freeze)
			{
				Cache.m_Tracks.erase(Item.m_Id);
				continue;
			}
			if(Shot.m_Freeze && Shot.m_Bouncing && Shot.m_Owner<0)
				Cache.m_Tracks[Item.m_Id]={Shot,World.GameTick()};
			else
			{
				Cache.m_Tracks.erase(Item.m_Id);
				ObserveShot(Cache,Id,G,World,Shot,Team);
			}
			continue;
		}
		if(Item.m_Type!=NETOBJTYPE_LASER && Item.m_Type!=NETOBJTYPE_DDNETLASER)continue;
		const auto Data=ExtractLaserInfo(Item.m_Type,Item.m_pData,&World,Ent.m_pDataEx);
		if((Data.m_Type!=LASERTYPE_DOOR && Data.m_Type!=LASERTYPE_FREEZE) ||
			!Active(World,Team,Data.m_SwitchNumber))continue;
		const bool Door=Data.m_Type==LASERTYPE_DOOR;
		if(FreezeOnly && Door)continue;
		Cache.m_Beams.push_back({Data.m_From,Data.m_To,Door});
		if(Door){Mix(Item.m_Id);Mix(round_to_int(Data.m_To.x));Mix(round_to_int(Data.m_To.y));}
	}
	// Map shotguns keep moving while temporarily outside the snapshot view.
	for(auto It=Cache.m_Tracks.begin();It!=Cache.m_Tracks.end();)
	{
		if(World.GameTick()-It->second.m_Seen>World.GameTickSpeed()*4)
			It=Cache.m_Tracks.erase(It);
		else
		{
			ObserveShot(Cache,Id,G,World,It->second.m_Shot,Team);
			++It;
		}
	}
	return Hash;
}
static bool DangerAt(const CHazards &Cache, vec2 P, int Tick)
{
	for(const auto &Shot : Cache.m_Shots[Tick])
		if(SegmentDistance(P,Shot.first,Shot.second) < 32.f) return true;
	for(const auto &B : Cache.m_Beams)
		if(SegmentDistance(P,B.m_A,B.m_B) < (B.m_Door ? 14.f : 29.f)) return true;
	return false;
}

}
