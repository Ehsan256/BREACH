#pragma once
#include <stdint.h>

// First bridge milestone: native practice locomotion, no GL context or native window.
// Single session, main thread only (the engine still has process-global state).
// All structs are fixed-width POD, default 4-byte alignment; increment ABI on change.
#ifdef __cplusplus
extern "C" {
#endif
#define BREACH_API __declspec(dllexport)
#define BREACH_PREVIEW_ABI 1

typedef struct BreachPreviewInput {
    uint32_t buttons; // Action bits from settings.h: movement 0..6, reload 7, fire 10, aim 11, inspect 13
    float mouse_dx, mouse_dy; // relative mouse counts, consumed once (not per substep)
} BreachPreviewInput;

typedef struct BreachPreviewSnapshot {
    uint32_t abi, tick;
    float player_x, player_y, player_z;
    float camera_x, camera_y, camera_z;
    float forward_x, forward_y, forward_z;
    float up_x, up_y, up_z;
    float fov;
    uint32_t flags; // bit 0 grounded, bit 1 crouched, bit 2 sprinting
} BreachPreviewSnapshot;

BREACH_API uint32_t breach_preview_abi(void);
// Returns 1 on success, 0 on invalid map / already active / failure.
BREACH_API int breach_preview_create(int32_t map_id);
BREACH_API void breach_preview_destroy(void);
// Advances with a 120 Hz accumulator, at most 0.25 s per call. Returns 1 on success.
BREACH_API int breach_preview_step(float dt, const BreachPreviewInput* input, BreachPreviewSnapshot* out);

// Additional presentation channel; does not change the original traversal ABI.
typedef struct BreachPreviewWeapon {
    uint32_t abi, weapon;
    int32_t magazine, reserve;
    uint32_t flags; // bit 0 magazine visible, bit 1 reloading
    float model[16], magazine_model[16]; // column-major, native view space
    float action_delta[3], action_rotation[3], muzzle[3];
    float view_fov, flash, ads;
} BreachPreviewWeapon;
BREACH_API int breach_preview_weapon(BreachPreviewWeapon* out, uint32_t size);
BREACH_API int breach_preview_select_weapon(int32_t weapon);
#ifdef __cplusplus
}
#endif
