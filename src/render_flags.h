#pragma once

// Optional compile-time switch for the client renderer.
// Default: disabled (0). Define A2_RENDER_ALL_WORLD_OBJECTS (e.g. add
// -DA2_RENDER_ALL_WORLD_OBJECTS to the build) to make the renderer ignore
// visibility-area restrictions: units/sacks/buildings outside the
// visibility zone are drawn anyway, and FOW does not cull objects.
#ifndef A2_RENDER_ALL_WORLD_OBJECTS
#define A2_RENDER_ALL_WORLD_OBJECTS 1
#endif
