#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_PET_MESSAGE_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_PET_MESSAGE_H
#include <base/str.h>
#include <string>
namespace FluffyPet
{
inline int &SettingsPage(){static int Page=0;return Page;}
inline constexpr const char *DEFAULT_TEXT="FluffyClient: {sender} погладил тебя 🐾";
inline bool BuildWhisper(const char *pTemplate,const char *pSender,const char *pTarget,std::string &Out)
{
    Out.clear();std::string Text;
    for(const char *p=pTemplate;*p;)
    {
        if(str_startswith(p,"{sender}")){Text+=pSender;p+=8;}
        else if(str_startswith(p,"{target}")){Text+=pTarget;p+=8;}
        else {const unsigned char C=*p++;Text+=(C<32 || C==127)?' ':(char)C;}
        if(Text.size()>400)return false;
    }
    if(Text.empty() || !*str_utf8_skip_whitespaces(Text.c_str()))return false;
    char Quoted[256];str_copy(Quoted,"\"");char *pDst=Quoted+1;
    // Same name escaping as chat completion and the existing whisper UI.
    str_escape(&pDst,pTarget,Quoted+sizeof(Quoted)-2);*pDst++='"';*pDst=0;
    Out=std::string("/w ")+Quoted+" "+Text;
    if(Out.size()>=480)return false;
    int Characters=0;
    for(const char *p=Out.c_str();*p;)if(str_utf8_decode(&p)<0 || ++Characters>255)return false;
    return true;
}
}
#endif
