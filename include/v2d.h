#ifndef V2D_H
#define V2D_H

#ifdef __cplusplus
extern "C" {
#endif

#define V2D_VERSION_STRING "0.1.0"

/* Library version string (e.g. "0.1.0"). */
const char *v2d_version(void);

/* Build identifier including the source revision and build time. */
const char *v2d_build_id(void);

/* Writable per-app data directory: "ux0:data/VITD00001". */
const char *v2d_user_dir(void);

/* Request the main loop to finish (WindowShouldClose() becomes true). */
void v2d_request_close(void);

/* Display pacing: 1 = 60 Hz, 2 = 30 Hz, 0 = uncapped (measurement only). */
void v2d_set_vblank_interval(int vblanks);

#ifdef __cplusplus
}
#endif

#endif /* V2D_H */
