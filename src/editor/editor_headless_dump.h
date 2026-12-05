#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class MapData;

// Data-producing side of the headless oracle (see editor_headless.h):
// hashing, file helpers, the model snapshot and the table dumps.

// Called once per artifact of a dump. name is relative to the dump target.
using OracleEmitFn = std::function<void(const char* name, const void* data, size_t size)>;

void Sha256Digest(const void* data, size_t size, uint8_t digest[32]);
std::string Sha256Hex(const void* data, size_t size);

bool WriteFileBytes(const char* path, const void* data, size_t size);
void MakeDirectories(const std::string& path);

// Canonical little-endian snapshot of every behavioural field of a map.
// view_state_valid: whether UpdateScreenCoords has run since the last view or
// map change; the fourteen fields it fills are written as zeros otherwise.
void BuildMapSnapshot(MapData* map, bool view_state_valid, std::vector<uint8_t>& out);

// Palette and lookup tables at the current time of day.
void DumpGfxTables(const OracleEmitFn& emit);
// Registry descriptors, templates, item names and text tables as one JSON.
void DumpAssets(const OracleEmitFn& emit);
// Frame walk of every .256 under data\graphics as one JSON.
void DumpSpriteTables(const OracleEmitFn& emit);
