#pragma once
/* Host test stub: critical sections are no-ops (tests are single-threaded). */
typedef struct { int unused; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED    { 0 }
#define portENTER_CRITICAL(mux)         ((void)(mux))
#define portEXIT_CRITICAL(mux)          ((void)(mux))
