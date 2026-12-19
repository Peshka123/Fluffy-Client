#ifndef GAME_CLIENT_BESTCLIENT_PET_STROKES_H
#define GAME_CLIENT_BESTCLIENT_PET_STROKES_H
// Independent of frame rate: a stroke is a held drag between opposite head edges.
namespace FluffyPet
{
struct CStrokes
{
    int m_Count=0,m_Side=0;
    bool m_Held=false;
    void Reset(){m_Count=0;m_Side=0;m_Held=false;}
    bool Update(float X,float Y,bool Held)
    {
        if(!Held || Y < -1.f || Y > 1.f || X < -1.35f || X > 1.35f)
        {m_Held=false;m_Side=0;return false;}
        const int Side=X<=-.65f?-1:(X>=.65f?1:0);
        if(!m_Held){m_Held=true;m_Side=Side;return false;}
        if(Side && !m_Side)m_Side=Side;
        else if(Side && Side!=m_Side){m_Side=Side;if(m_Count<3)++m_Count;return m_Count==3;}
        return false;
    }
};
}
#endif
