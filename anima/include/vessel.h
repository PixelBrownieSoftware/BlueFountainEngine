#ifndef VESSEL_H
#define VESSEL_H

#include <stdbool.h>
#include <stddef.h>

struct GameContext;

/*
 * Blue Energy Soul Vessel saves: encrypted, authenticated .besvsl containers.
 * The application key is embedded (portable/casual keylock, not DRM).
 * C owns only the container/crypto/atomic-IO primitives; BEAL owns policy
 * and slot listing.
 */
bool vessel_save_data(const struct GameContext *ctx, const char *slot,
                      const char *data, size_t length);
int vessel_load_data(const struct GameContext *ctx, const char *slot,
                     char **plain_out, size_t *length_out, bool *missing);
bool vessel_slot_exists(const struct GameContext *ctx, const char *slot);
bool vessel_slot_delete(const struct GameContext *ctx, const char *slot);
bool vessel_slot_path(const struct GameContext *ctx, const char *slot,
                      char *out, size_t out_size);
bool vessel_save_directory(const struct GameContext *ctx,
                           char *out, size_t out_size);

#endif
