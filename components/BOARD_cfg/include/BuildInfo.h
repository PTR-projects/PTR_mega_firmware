#pragma once

/**
 * @brief Firmware build information (header only).
 *
 * Written into BuildInfo_gen.h (same folder, not committed) by
 * helpers/gen_build_info.py, a PlatformIO pre-script, before every build.
 * A build without that header (plain idf.py) gets the fallbacks below.
 *
 *   BUILD_INFO_GIT_HASH       short commit hash, e.g. "6406ec0"
 *   BUILD_INFO_GIT_HASH_FULL  full commit hash (40 hex), "" if unknown
 *   BUILD_INFO_GIT_DIRTY      1 when tracked files had uncommitted changes, else 0
 *   BUILD_INFO_DATE           build time, ISO 8601 with offset, e.g. "2026-12-11T17:48:05+01:00"
 *   BUILD_INFO_HOST           name of the computer that built it, "" if unknown
 *   BUILD_INFO_VERSION        short hash for display: "6406ec0" or "6406ec0-dirty"
 *
 * The header changes every build (build time): include it only where needed.
 */

#if defined(__has_include)
#if __has_include("BuildInfo_gen.h")
#include "BuildInfo_gen.h"
#endif
#endif

#ifndef BUILD_INFO_GIT_HASH
#define BUILD_INFO_GIT_HASH       "unknown"
#endif
#ifndef BUILD_INFO_GIT_HASH_FULL
#define BUILD_INFO_GIT_HASH_FULL  ""
#endif
#ifndef BUILD_INFO_GIT_DIRTY
#define BUILD_INFO_GIT_DIRTY      0
#endif
#ifndef BUILD_INFO_DATE
#define BUILD_INFO_DATE           __DATE__ " " __TIME__
#endif
#ifndef BUILD_INFO_HOST
#define BUILD_INFO_HOST           ""
#endif

#if BUILD_INFO_GIT_DIRTY
#define BUILD_INFO_VERSION        BUILD_INFO_GIT_HASH "-dirty"
#else
#define BUILD_INFO_VERSION        BUILD_INFO_GIT_HASH
#endif
