#include "session.h"
#include <mutex>
#include <vector>

struct Session
{
    uint32_t ID1;
    uint32_t ID2;
    uint32_t Value;
};

std::vector<Session> Sessions;
std::mutex SessionsMutex;

void SESSION_Lock()
{
    SessionsMutex.lock();
}

void SESSION_Unlock()
{
    SessionsMutex.unlock();
}

void SESSION_AddLogin(uint32_t id1, uint32_t id2)
{
    SESSION_DelLogin(id1, id2);

    Session s;
    s.ID1 = id1;
    s.ID2 = id2;
    s.Value = 0xFFFFFFFFu;
    Sessions.push_back(s);
}

void SESSION_SetLogin(uint32_t id1, uint32_t id2, uint32_t value)
{
    for(std::vector<Session>::iterator it = Sessions.begin(); it != Sessions.end(); ++it)
    {
        Session& s = (*it);
        if(s.ID1 == id1 && s.ID2 == id2) s.Value = value;
    }
}

uint32_t SESSION_GetLogin(uint32_t id1, uint32_t id2)
{
    uint32_t value = 0xFFFFFFFFu;
    for(std::vector<Session>::iterator it = Sessions.begin(); it != Sessions.end(); ++it)
    {
        Session& s = (*it);
        if(s.ID1 == id1 && s.ID2 == id2)
        {
            value = s.Value;
            break;
        }
    }
    return value;
}

void SESSION_DelLogin(uint32_t id1, uint32_t id2)
{
    for(std::vector<Session>::iterator it = Sessions.begin(); it != Sessions.end(); )
    {
        Session& s = (*it);
        if(s.ID1 == id1 && s.ID2 == id2)
        {
            it = Sessions.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void SESSION_Clear()
{
    Sessions.clear();
}

size_t SESSION_Count()
{
    return Sessions.size();
}
