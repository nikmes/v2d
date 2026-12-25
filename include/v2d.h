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

#ifdef __cplusplus
}
#endif

#endif /* V2D_H */
