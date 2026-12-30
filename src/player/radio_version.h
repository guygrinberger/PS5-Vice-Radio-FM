// One version and configuration header for GTA VI - Vice Radio FM: player, web page, and in-game overlay menu.
#pragma once
#define RADIO_NAME "Vice Radio FM"
#define RADIO_VERSION "1.1.1"
#define RADIO_MIN_FW_BCD 0x14420000u       /* minimum supported PS5 firmware: 14.42 (packed BCD) */
#define RADIO_MIN_FW_STR "14.42"
#define RADIO_MIN_GAME_VER "01.003.000"    /* minimum supported GTA VI contentVersion: 1.003 */
#define RADIO_MIN_GAME_SHORT "1.003"
#define RADIO_MAX_STATIONS 128             /* saved web radio stations in stations.txt */
#define RADIO_DATA "/data/gta6-vice-radio-fm"   /* all persistent data, tokens, caches and logs on the PS5 */
#define RADIO_MENU_CONF RADIO_DATA "/menu.txt"  /* menu settings; the player also watches lang= */
#define RADIO_WEB_PORT 9180                /* TCP, all interfaces: browser setup & control UI */
#define RADIO_CTL_PORT 9181                /* UDP, loopback: local control commands */
#define RADIO_LOCK_PORT 9182               /* UDP, loopback: single-instance lock */
/* Fixed folder indices shared across player, menu, and web server */
#define F_SPOTIFY  0
#define F_YTMUSIC  1
#define F_SC       2
#define F_STATIONS 3
#ifdef RADIO_ONE
#define RADIO_BUILD "one"                  /* gta6-vice-radio-fm.elf: player + menu in one process */
#else
#define RADIO_BUILD "two"                  /* separate development payloads */
#endif
