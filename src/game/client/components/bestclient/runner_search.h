// Included inside FluffyRun. Expand sequences of short input holds using
// the game's own quantized physics. Keep a safe suffix between decisions.
static float Margin(CCollision *C, vec2 P)
{
	const int Index = C->GetPureMapIndex(P);
	const int W = Plan.m_Width;
	float Clear = 16.f;
	const vec2 Offset = P - C->GetPos(Index);
	const int Dx = Offset.x >= 0 ? 1 : -1;
	const int Dy = Offset.y >= 0 ? W : -W;
	const float X = 16.f - absolute(Offset.x);
	const float Y = 16.f - absolute(Offset.y);
	auto Unsafe = [&](int At) {
		return At < 0 || At >= (int)Plan.m_Cost.size() ||
			Hazard(C->GetTileIndex(At)) || Hazard(C->GetFrontTileIndex(At));
	};
	if(Unsafe(Index + Dx)) Clear = X;
	if(Unsafe(Index + Dy)) Clear = std::min(Clear, Y);
	if(Unsafe(Index + Dx + Dy)) Clear = std::min(Clear, std::max(X,Y));
	return Clear;
}

// A freeze shot cannot be passed head-on in a one-tile lane. Check how
// long it takes to reach the next opening before committing to the lane.
static bool Trapped(CCollision *C, vec2 P, vec2 Guide, int Tick)
{
	if(Plan.m_Tracks.empty())return false;
	const int W=Plan.m_Width;
	const int Id=C->GetPureMapIndex(P);
	const bool Vertical=absolute(Guide.y)>absolute(Guide.x);
	const int Side=Vertical?1:W;
	const int Forward=Vertical?(Guide.y<0?-W:W):(Guide.x<0?-1:1);
	auto Blocked=[](int Index){
		return Index<0 || Index>=(int)Plan.m_Cost.size() || Plan.m_Cost[Index]==~0u;
	};
	if(!Blocked(Id-Side) || !Blocked(Id+Side))return false;
	const vec2 Dir=Vertical?vec2(0,Forward>0?1:-1):vec2(Forward>0?1:-1,0);
	for(int i=1;i<=16;i++)
	{
		const int Next=Id+i*Forward;
		if(Blocked(Next))break;
		const vec2 Center=C->GetPos(Next);
		const int Arrival=Tick+std::max(0,int(dot(Center-P,Dir)/13.f));
		for(int j=Arrival;j<=Arrival+4;j++)
			for(const auto &Shot:Plan.m_Shots[j])
				if(dot(Shot.second-Shot.first,Dir)<-1.f && distance(Shot.second,Center)<36.f)return true;
		if(!Blocked(Next-Side) || !Blocked(Next+Side))break;
	}
	return false;
}

static bool Search(CGameWorld &World,CCharacter *Chr,const CNetObj_PlayerInput &Raw,float Initial)
{
	auto *C = World.Collision();
	const auto &Core = *Chr->Core();
	const int Tick = World.GameTick();
	const int Team = Chr->Team();
	if(Core.HookedPlayer() >= 0 || Core.m_Jumps != 2 || Core.m_EndlessJump ||
		C->IsSpeedup(C->GetPureMapIndex(Core.m_Pos))) return false;
	const int Target = Plan.m_Started ? TILE_FINISH : TILE_START;
	auto Follow = [&]() {
		Plan.m_Input = Plan.m_Path[Plan.m_Next++].m_Input;
		Plan.m_PathTick = Tick;
		Plan.m_Valid = true;
		Status = Plan.m_Started ? "К финишу" : "К старту";
		return true;
	};
	if(Plan.m_PathTick + 1 == Tick && Plan.m_Next < (int)Plan.m_Path.size())
	{
		const auto &Step = Plan.m_Path[Plan.m_Next];
		bool Exact = Step.m_From == Core.m_Pos && distance(Step.m_Vel,Core.m_Vel)<.02f &&
			Step.m_HookState == Core.m_HookState && Step.m_Jumped == Core.m_Jumped;
		if(Exact)
		{
			for(int i=Plan.m_Next;i<(int)Plan.m_Path.size();i++)
				if(DangerAt(Plan,Plan.m_Path[i].m_From,i-Plan.m_Next)){Exact=false;break;}
			if(Exact && Plan.m_Next < 5) return Follow();
		}
		if(!Exact)Plan.m_Path.clear();
	}
	else Plan.m_Path.clear();

	constexpr int Hold = 4;
	constexpr int Depth = 9;
	constexpr int Width = 12;
	struct CNode
	{
		CCharacterCore m_Core;
		CNetObj_PlayerInput m_Action;
		float m_Value, m_Penalty;
		int m_Parent, m_Duration;
	};
	std::array<std::vector<CNode>,Depth+1> Layers;
	std::vector<CNode> Options;
	Options.reserve(Width*24);
	Layers[0].push_back({Core,Raw,0,0,-1,0});
	Layers[0][0].m_Core.SetCoreWorld(nullptr,C,nullptr);
	const int64_t Deadline=time_get_impl()+time_freq()/160;
	int Reached=0;
	bool Goal=false;
	auto Advance = [&](CCharacterCore &State,const CNetObj_PlayerInput &Input){
		State.m_Input=Input;
		State.Tick(true);
		State.Move();
		State.Quantize();
	};
	for(int Level=0;Level<Depth;Level++)
	{
		Options.clear();
		for(int Parent=0;Parent<(int)Layers[Level].size();Parent++)
		{
			const auto &Base=Layers[Level][Parent];
			const auto &A=Base.m_Core;
			vec2 Guide;
			Remaining(C,A.m_Pos,Guide);
			const int Forward=Guide.x>.15f?1:Guide.x<-.15f?-1:0;
			auto Try = [&](int Move,bool Jump,bool Hook,vec2 Aim) {
				if(Jump && (A.m_Jumped&1 || (A.m_Jumped&2 && !C->IsOnGround(A.m_Pos,28.f))))return;
				auto Input=Raw;
				Input.m_Direction=Move;
				Input.m_Jump=Jump;
				Input.m_Hook=Hook;
				if(Hook){Input.m_TargetX=round_to_int(Aim.x*400);Input.m_TargetY=round_to_int(Aim.y*400);}
				CCharacterCore State=A;
				float Penalty=Base.m_Penalty+(Jump?1.f:0.f)+(Hook?.1f:0.f);
				for(int j=0;j<Hold;j++)
				{
					const vec2 From=State.m_Pos;
					if(DangerAt(Plan,From,Level*Hold+j))return;
					Advance(State,Input);
					const vec2 P=State.m_Pos;
					if(FluffyAvoid::UnsafeEnd(C,P) || Closed(World,Team,C->GetPureMapIndex(P)))return;
					if(C->GetPureMapIndex(From)!=C->GetPureMapIndex(P))
					{
						for(int Index:C->GetMapIndices(From,P))
							if(Hazard(C->GetTileIndex(Index)) || Hazard(C->GetFrontTileIndex(Index)) ||
								C->IsTeleport(Index) || C->IsEvilTeleport(Index))return;
					}
					const float Gap=Margin(C,P);
					Penalty+=std::max(0.f,8.f-Gap)*.8f;
					if(Touches(C,P,Target))
					{
						Goal=true;
						Options.push_back({State,Input,1e6f-j*100.f-Penalty,Penalty,Parent,j+1});
						return;
					}
				}
				vec2 Next;
				const float Left=Remaining(C,State.m_Pos,Next);
				if(Left>1e8f)return;
				if(Trapped(C,State.m_Pos,Next,(Level+1)*Hold))Penalty+=250.f;
				const float Value=Initial-Left+dot(Next,State.m_Vel)*1.6f-Penalty;
				Options.push_back({State,Input,Value,Penalty,Parent,Hold});
			};
			const bool Held=A.m_HookState==HOOK_GRABBED || A.m_HookState==HOOK_FLYING;
			for(int Move:{-1,0,1})
			{
				Try(Move,false,false,Guide);
				Try(Move,true,false,Guide);
				if(Held)
				{
					Try(Move,false,true,A.m_HookDir);
					Try(Move,true,true,A.m_HookDir);
				}
			}
			if(A.m_HookState==HOOK_IDLE)
			{
				for(int i=0;i<12;i++)
				{
					const vec2 Aim=i==0 ? Guide : direction(-pi*.5f+(i-1)*pi/6.f);
					if(length(Aim)<.5f)continue;
					Try(Forward,false,true,Aim);
					Try(Forward==0 ? (Aim.x<0 ? 1:-1) : -Forward,false,true,Aim);
				}
			}
		}
		if(Options.empty())break;
		auto &Next=Layers[Level+1];
		Next.reserve(Width);
		std::sort(Options.begin(),Options.end(),[](const auto &A,const auto &B){return A.m_Value>B.m_Value;});
		for(const auto &Node:Options)
		{
			bool Similar=false;
			for(const auto &Kept:Next)
				if(distance(Kept.m_Core.m_Pos,Node.m_Core.m_Pos)<14.f &&
					distance(Kept.m_Core.m_Vel,Node.m_Core.m_Vel)<4.f &&
					(Kept.m_Core.m_Jumped&2)==(Node.m_Core.m_Jumped&2)){Similar=true;break;}
			if(Similar)continue;
			Next.push_back(Node);
			if(Next.size()==Width)break;
		}
		Reached=Level+1;
		if(Goal || time_get_impl()>Deadline)break;
	}
	if(!Goal && (int)Plan.m_Path.size()-Plan.m_Next>Reached*Hold) return Follow();
	if(!Reached)return false;
	int At=0;
	const CNode *aChosen[Depth];
	for(int i=Reached;i>0;i--)
	{
		aChosen[i-1]=&Layers[i][At];
		At=aChosen[i-1]->m_Parent;
	}
	Plan.m_Path.clear();
	Plan.m_Next=0;
	auto State=Layers[0][0].m_Core;
	for(int i=0;i<Reached;i++)
		for(int j=0;j<aChosen[i]->m_Duration;j++)
		{
			const auto &Input=aChosen[i]->m_Action;
			Plan.m_Path.push_back({Input,State.m_Pos,State.m_Vel,State.m_HookState,State.m_Jumped});
			Advance(State,Input);
		}
	return Follow();
}
