#pragma once

// Compile-time switch for the active spell effects HUD (VisEffects) and the
// related effect-duration protocol extension (UNKNOWN_AD variant).
// Enabled by default, but forced off on Tangar/HAT builds.
#if defined(A2TANGAR_HAT)
#  ifdef A2_ENABLE_EFFECTS_HUD
#    undef A2_ENABLE_EFFECTS_HUD
#  endif
#  define A2_ENABLE_EFFECTS_HUD 0
#elif !defined(A2_ENABLE_EFFECTS_HUD)
#  define A2_ENABLE_EFFECTS_HUD 1
#endif
