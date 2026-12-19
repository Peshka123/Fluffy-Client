#ifndef ENGINE_CLIENT_INPUT_HISTORY_H
#define ENGINE_CLIENT_INPUT_HISTORY_H
#include <cstddef>
// Original DDNet/BestClient ordering: FIRST array match for the highest tick.
template<typename TInput, std::size_t N>
int InputAtOrBefore(const TInput (&aInputs)[N], int Tick)
{
    int Best = -1;
    for(std::size_t i = 0; i < N; ++i)
        if(aInputs[i].m_Tick >= 0 && aInputs[i].m_Tick <= Tick &&
            (Best < 0 || aInputs[i].m_Tick > aInputs[Best].m_Tick))
            Best = (int)i;
    return Best;
}
#endif
