#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_ANIMATED_GUNPACKS_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_ANIMATED_GUNPACKS_H
#include <engine/graphics.h>
#include <engine/storage.h>
#include <engine/shared/config.h>
#include <generated/client_data.h>
#include <base/time.h>
#include <base/str.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace FluffyGunpacks
{
inline int FrameAt(double Seconds,int Fps,int Count)
{
    if(Count<=1 || !std::isfinite(Seconds) || Seconds<0) return 0;
    return (int)std::fmod(std::floor(Seconds*std::clamp(Fps,1,60)),(double)Count);
}
struct CPack
{
    std::string m_Name;
    std::vector<std::array<IGraphics::CTextureHandle,12>> m_Frames;
    void Clear(IGraphics *pG)
    {
        for(auto &Frame:m_Frames)for(auto &Texture:Frame)if(Texture.IsValid())pG->UnloadTexture(&Texture);
        m_Frames.clear();m_Name.clear();
    }
    IGraphics::CTextureHandle Texture(int Weapon,bool Cursor=false) const
    {
        if(m_Frames.empty())return {};
        const int Frame=FrameAt(time_get()/(double)time_freq(),g_Config.m_FcGunpackFps,(int)m_Frames.size());
        return m_Frames[Frame][std::clamp(Weapon,0,5)+(Cursor?6:0)];
    }
};
struct CState
{
    CPack m_Active,m_Preview;
    std::vector<std::string> m_Names;
    std::string m_Error,m_Attempted;
    bool m_Scanned=false;
    uint64_t m_SeenFrames=0;
    int m_LastBodyFrame=-1,m_LastCursorFrame=-1;
    int m_LastWeapon=-1;
    static int Scan(const char *pName,int IsDir,int,void *pUser)
    {
        auto *pNames=static_cast<std::vector<std::string> *>(pUser);
        if(IsDir && pName[0]!='.' && str_length(pName)<96)pNames->emplace_back(pName);
        return 0;
    }
    void Refresh(IStorage *pS)
    {
        pS->CreateFolder("FluffyClient",IStorage::TYPE_SAVE);
        pS->CreateFolder("FluffyClient/animated_gunpacks",IStorage::TYPE_SAVE);
        m_Names.clear();pS->ListDirectory(IStorage::TYPE_SAVE,"FluffyClient/animated_gunpacks",Scan,&m_Names);
        std::sort(m_Names.begin(),m_Names.end());m_Scanned=true;
    }
    static int ScanFrame(const char *pName,int IsDir,int,void *pUser)
    {
        if(IsDir)return 0;
        auto &Names=*static_cast<std::vector<std::string> *>(pUser);
        if(str_startswith(pName,"frame_") && str_endswith(pName,".png"))Names.emplace_back(pName);
        return 0;
    }
    bool Load(IGraphics *pG,IStorage *pS,const std::string &Name,CPack &Into)
    {
        if(Name.empty() || Name.size()>=96 || Name.find('/')!=std::string::npos || Name.find('\\')!=std::string::npos || Name=="." || Name=="..")return false;
        const std::string Root="FluffyClient/animated_gunpacks/"+Name;
        std::vector<std::string> Files;pS->ListDirectory(IStorage::TYPE_SAVE,Root.c_str(),ScanFrame,&Files);
        std::sort(Files.begin(),Files.end());
        if(Files.empty() || Files.size()>64){m_Error="Пак должен содержать от 1 до 64 кадров frame_000.png…";return false;}
        CPack Candidate;Candidate.m_Name=Name;
        const int Sprites[]={SPRITE_WEAPON_HAMMER_BODY,SPRITE_WEAPON_GUN_BODY,SPRITE_WEAPON_SHOTGUN_BODY,SPRITE_WEAPON_GRENADE_BODY,SPRITE_WEAPON_LASER_BODY,SPRITE_WEAPON_NINJA_BODY,
            SPRITE_WEAPON_HAMMER_CURSOR,SPRITE_WEAPON_GUN_CURSOR,SPRITE_WEAPON_SHOTGUN_CURSOR,SPRITE_WEAPON_GRENADE_CURSOR,SPRITE_WEAPON_LASER_CURSOR,SPRITE_WEAPON_NINJA_CURSOR};
        size_t Width=0,Height=0,Budget=0;
        for(size_t i=0;i<Files.size();++i)
        {
            char Expected[32];str_format(Expected,sizeof(Expected),"frame_%03d.png",(int)i);
            if(Files[i]!=Expected){m_Error=std::string("Отсутствует или неверно назван кадр: ")+Expected;Candidate.Clear(pG);return false;}
            const std::string Path=Root+"/"+Files[i];CImageInfo Image;
            if(!pG->LoadPng(Image,Path.c_str(),IStorage::TYPE_SAVE)) {m_Error="Не удалось прочитать PNG: "+Files[i];Candidate.Clear(pG);return false;}
            if(Image.m_Width==0 || Image.m_Width>4096 || Image.m_Height>2048 || Image.m_Width%32 || Image.m_Height%16 || (Image.m_Format!=CImageInfo::FORMAT_RGBA && Image.m_Format!=CImageInfo::FORMAT_RGB) ||
                (i && (Width!=Image.m_Width || Height!=Image.m_Height)))
            {m_Error="Нужны одинаковые RGBA PNG: лист 32×16 ячеек, до 4096×2048.";Candidate.Clear(pG);return false;}
            Width=Image.m_Width;Height=Image.m_Height;
            Budget+=Width*Height*2; // Cropped body/cursor textures occupy under 1/4 of RGBA sheet.
            if(Budget>64*1024*1024){m_Error="Пак превышает бюджет текстур 64 МБ.";Candidate.Clear(pG);return false;}
            Candidate.m_Frames.emplace_back();auto &Frame=Candidate.m_Frames.back();
            for(int j=0;j<12;++j){Frame[j]=pG->LoadSpriteTexture(Image,std::nullopt,&g_pData->m_aSprites[Sprites[j]]);if(!Frame[j].IsValid()) {m_Error="Не удалось загрузить текстуры кадра: "+Files[i];Candidate.Clear(pG);return false;}}
        }
        Into.Clear(pG);Into=std::move(Candidate);m_Error.clear();return true;
    }
    void Restore(IGraphics *pG,IStorage *pS)
    {
        const std::string Name=g_Config.m_FcGunpack;
        if(Name==m_Attempted)return;
        m_Attempted=Name;
        if(Name.empty())m_Active.Clear(pG);
        else Load(pG,pS,Name,m_Active);
    }
    bool Apply(IGraphics *pG,IStorage *pS,const std::string &Name)
    {
        if(Name.empty()){m_Active.Clear(pG);m_Error.clear();}
        else if(!Load(pG,pS,Name,m_Active))return false;
        m_SeenFrames=0;m_LastBodyFrame=m_LastCursorFrame=m_LastWeapon=-1;
        str_copy(g_Config.m_FcGunpack,Name.c_str(),sizeof(g_Config.m_FcGunpack));m_Attempted=Name;return true;
    }
    void Shutdown(IGraphics *pG){m_Active.Clear(pG);m_Preview.Clear(pG);m_Attempted.clear();m_Scanned=false;}
};
// Procedural circles only. Individual body segments cross the cursor plane
// independently, so the far half is drawn behind and the near half in front.
inline uint64_t &OrbitDrawCounter(){static uint64_t Count=0;return Count;}
inline void DrawOrbit(IGraphics *pG,vec2 Center,float Size,float Alpha,bool Front)
{
    if(!g_Config.m_FcCursorOrbit || g_Config.m_FcHexxedxx)return;
    if(Front)++OrbitDrawCounter();
    const double Phase=time_get()/(double)time_freq()*g_Config.m_FcGunpackFps/36.0*6.28318530718;
    pG->TextureClear();pG->QuadsBegin();pG->QuadsSetRotation(0);
    for(int Segment=9;Segment>=0;--Segment) {
        const double A=Phase-Segment*.12;
        const float Depth=std::sin(A);
        if((Depth>=0)!=Front)continue;
        const float T=1.f-Segment/10.f;
        const vec2 P=Center+vec2(Size*.78f*std::cos(A),Size*.18f*Depth);
        const float Radius=Size*(.022f+.065f*T)*(.87f+.13f*Depth);
        const float Opacity=Alpha*(.62f+.38f*(Depth+1.f)*.5f);
        const ColorRGBA Head=color_cast<ColorRGBA>(ColorHSLA(g_Config.m_FcCursorOrbitHead,true));
        const ColorRGBA Tail=color_cast<ColorRGBA>(ColorHSLA(g_Config.m_FcCursorOrbitTail,true));
        ColorRGBA Core(mix(Tail.r,Head.r,T),mix(Tail.g,Head.g,T),mix(Tail.b,Head.b,T),mix(Tail.a,Head.a,T)*Opacity);
        ColorRGBA Edge(Core.r,Core.g,Core.b,0.f);
        pG->SetColor4(Core,Edge,Edge,Edge);
        IGraphics::CFreeformItem Fan[16];
        for(int i=0;i<16;++i) {
            const float A1=i*6.2831853f/16.f,A2=(i+.5f)*6.2831853f/16.f,A3=(i+1.f)*6.2831853f/16.f;
            Fan[i]=IGraphics::CFreeformItem(P,P+vec2(std::cos(A1),std::sin(A1))*Radius,
                P+vec2(std::cos(A3),std::sin(A3))*Radius,P+vec2(std::cos(A2),std::sin(A2))*Radius);
        }
        pG->QuadsDrawFreeform(Fan,16);
    }
    pG->QuadsEnd();pG->SetColor(1,1,1,1);
}
inline CState &State(){static CState S;return S;}
inline IGraphics::CTextureHandle Weapon(IGraphics *pG,IStorage *pS,int Weapon,IGraphics::CTextureHandle Original,bool Cursor=false)
{
    auto &S=State();S.Restore(pG,pS);const auto Texture=S.m_Active.Texture(Weapon,Cursor);
    if(Texture.IsValid()) {
        const int Frame=FrameAt(time_get()/(double)time_freq(),g_Config.m_FcGunpackFps,(int)S.m_Active.m_Frames.size());
        S.m_SeenFrames|=(uint64_t(1)<<Frame);
        if(Cursor)S.m_LastCursorFrame=Frame;else {S.m_LastBodyFrame=Frame;S.m_LastWeapon=Weapon;}
    }
    return Texture.IsValid()?Texture:Original;
}
}
#endif
