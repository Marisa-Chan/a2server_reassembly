#pragma once

#include <cstdint>
#include <string>

bool AcquireServerInstanceMutex(uint32_t server_id, const std::string& ip_address);
void ReleaseServerInstanceMutex();

void MapRotation();
void NotifyAboutMapRotation(int32_t remaining_ms, int32_t throttle_div_16);
