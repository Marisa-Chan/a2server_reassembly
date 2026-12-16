#include "version.h"
#include <map>

namespace Version
{
    constexpr size_t kMaxSessions = 4096;
    uint32_t Current = 0;
    std::map<uint32_t, uint32_t> Keys;
}

uint32_t V_AddSession(uint32_t key)
{
    while (Version::Keys.size() >= Version::kMaxSessions) {
        Version::Keys.erase(Version::Keys.begin());
    }
    uint32_t k = Version::Current;
    Version::Keys[k] = key;
    Version::Current++;
    return k;
}

void V_ChangeSession(uint32_t session, uint32_t key)
{
    auto it = Version::Keys.find(session);
    if (it != Version::Keys.end()) {
        it->second = key;
    }
}

uint32_t V_GetSession(uint32_t session)
{
    auto it = Version::Keys.find(session);
    if (it != Version::Keys.end()) {
        return it->second;
    }
    return 0;
}

void V_DelSession(uint32_t session)
{
    Version::Keys.erase(session);
}

void V_ClearSessions()
{
    Version::Keys.clear();
    Version::Current = 0;
}

size_t V_SessionCount()
{
    return Version::Keys.size();
}
