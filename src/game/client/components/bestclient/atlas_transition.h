#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_ATLAS_TRANSITION_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_ATLAS_TRANSITION_H
#include <algorithm>

namespace FluffyAtlas
{
constexpr int SEAL_COUNT=14;
struct CTransition
{
    static constexpr float DURATION = .200f;
    float m_Progress = 0.f;
    int m_Selected = 9;
    bool m_Open = false;
    int m_SoundEvent = 0;
    void Return() { if(m_Open || m_Progress>0.f) m_SoundEvent=2; m_Open = false; }
    void Select(int Index)
    {
        if(Index < 0 || Index >= SEAL_COUNT) return;
        // Each new seal unfolds from its own position.
        if(!m_Open) m_SoundEvent=1;
        else if(m_Selected!=Index) m_SoundEvent=3;
        if(m_Selected!=Index) m_Progress=0.f;
        m_Selected = Index;
        m_Open = true;
    }
    void Advance(float Dt, bool Animate)
    {
        if(!Animate)
        {
            m_Progress = m_Open ? 1.f : 0.f;
            return;
        }
        m_Progress = std::clamp(m_Progress + (m_Open ? 1.f : -1.f) * std::clamp(Dt,0.f,.05f) / DURATION, 0.f,1.f);
    }
    bool ContentVisible() const { return m_Open && m_Progress == 1.f; }
    float Eased() const { return m_Progress*m_Progress*(3.f-2.f*m_Progress); }
};
inline CTransition &State() { static CTransition s_State; return s_State; }
inline bool &ExternalRequest() { static bool s_Request=false; return s_Request; }
}
#endif
