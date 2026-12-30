#pragma once
#include <stdint.h>
#include <sys/types.h>
typedef void (*log_fn)(const char *fmt, ...);
struct game_offsets;

/* Starts the game hook module. `data_dir` is checked for optional offsets_<TITLEID>.ini / offsets.ini profiles. */
void game_init(log_fn log, const char *data_dir);
/* Records detected running GTA VI title ID (PPSA01547 / PPSA29660 / PPSA38500) and game version. */
void game_set_title(const char *title_id, const char *game_ver);
/* The active resolved offsets (read-only after resolution). */
const struct game_offsets *game_active_offsets(void);
/* Call a few times a second with the game's pid (-1 = no game): resolves ASLR base + 1.003+ AOB signatures,
   maps the zero-collision native mixer block, and unlocks our custom station on the radio wheel. */
void game_tick(pid_t pid, double now);
/* 1 when the native audio mixer is installed and ready to accept PCM frames. */
int game_hook_active(void);
/* 1 when GTA VI's audio engine is actively pulling frames for our station (mixer ticks advancing). */
int game_mixer_playing(void);
/* Frames currently queued in the native audio ring (-1 when no mixer block is active). */
long game_ring_fill(void);
/* Writes `n` interleaved stereo int16 frames at 48 kHz into the native audio ring. */
void game_ring_write(const int16_t *frames, uint32_t n);
/* Sets the mixer's int16->float gain scale (volume / 100.0f / 32768.0f, or 0.0f when muted on foot). */
void game_ring_gain(float gain);
/* Immediately drops queued audio frames on track skip / station change. */
void game_ring_flush(void);

/* Where the player stands: 1 = in a vehicle tuned to our station, 0 = not, -1 = unknown.
   `on_foot` gets 1 when there is no vehicle. */
int game_heard(int *on_foot);
/* How many radios near the player play our station right now, -1 when unknown. */
int game_room(void);
/* Shows `label` ("<folder>~n~<title>") under our station in the radio wheel via data-only text_store update. */
void game_label(const char *label, int sources, int volume, int lang);
/* Our station pointer in the game's memory, 0 while not set up. */
uint64_t game_station(void);
enum { PAD_NONE, PAD_NEXT, PAD_PREV, PAD_FOLDER, PAD_PAUSE, PAD_VOL_DOWN, PAD_VOL_UP };
/* The game's time flags (0 = unreadable). */
uint32_t game_flags(void);
/* Native in-game controller polling (pad.c): call every 50 ms; returns PAD_*. */
int pad_poll(pid_t pid, uint64_t station, int heard, long long now_ms);
