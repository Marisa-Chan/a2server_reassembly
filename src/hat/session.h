#ifndef SESSION_HPP_INCLUDED
#define SESSION_HPP_INCLUDED

#include <cstddef>
#include <cstdint>

void SESSION_AddLogin(uint32_t id1, uint32_t id2);
void SESSION_SetLogin(uint32_t id1, uint32_t id2, uint32_t value);
uint32_t SESSION_GetLogin(uint32_t id1, uint32_t id2);
void SESSION_DelLogin(uint32_t id1, uint32_t id2);
void SESSION_Clear();
size_t SESSION_Count();

#endif // SESSION_HPP_INCLUDED
