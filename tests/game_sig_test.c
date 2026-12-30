// Host test of GTA VI 1.003+ offset resolver, AOB signature scanner, and dynamic cave assemblers.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "game_sig.h"
#include "txt_cave.h"

int main(void) {
    struct game_offsets o;
    game_sig_defaults(&o);
    assert(o.base == 0x400000ULL && o.radio_obj == 0xDCEC6C0ULL && o.o_wheel == 0x964u && o.from_ini == 0);

    /* offsets.ini parsing */
    const char *ini =
        "# GTA VI 01.003.000 custom profile\n"
        "radio_obj = 0xDE10000\n"
        "o_wheel = 0x968\n"
        "txt_site = 0x1F80000 ; inline comment\n"
        "mvfg_bridge = 0xE800000\n"
        "unknown_key = 0x1234\n";
    int n = game_sig_parse_ini(ini, &o);
    assert(n == 4 && o.from_ini == 1);
    assert(o.radio_obj == 0xDE10000ULL && o.o_wheel == 0x968u && o.txt_site == 0x1F80000ULL && o.mvfg_bridge == 0xE800000ULL);

    /* AOB signature scan: SIG_RIP, SIG_IMM32, SIG_IMM8, SIG_MATCH, and duplicate rejection */
    uint8_t code[64];
    memset(code, 0x90, sizeof code);
    /* at RVA 0x100010: 48 8B 05 78 56 34 12  (mov rax, [rip + 0x12345678]) -> target = 0x100017 + 0x12345678 */
    uint8_t insn[] = { 0x48, 0x8B, 0x05, 0x78, 0x56, 0x34, 0x12, 0x8B, 0x80, 0x64, 0x09, 0x00, 0x00 };
    memcpy(code + 16, insn, sizeof insn);
    uint64_t val = 0;
    assert(game_sig_scan_buf(code, sizeof code, 0x100000ULL, "48 8B 05 ?? ?? ?? ?? 8B 80", SIG_RIP, 3, 7, 0, &val) == 1);
    assert(val == 0x100017ULL + 0x12345678ULL);
    assert(game_sig_scan_buf(code, sizeof code, 0x100000ULL, "8B 80 ?? ?? ?? ??", SIG_IMM32, 2, 0, 0, &val) == 1);
    assert(val == 0x964u);
    assert(game_sig_scan_buf(code, sizeof code, 0x100000ULL, "48 8B 05 ?? ?? ?? ??", SIG_MATCH, 0, 0, 0, &val) == 1);
    assert(val == 0x100010ULL);
    /* Duplicate SIG_MATCH (conflicting RVAs) returns -1 */
    memcpy(code + 40, insn, 7);
    assert(game_sig_scan_buf(code, sizeof code, 0x100000ULL, "48 8B 05 ?? ?? ?? ??", SIG_MATCH, 0, 0, 0, &val) == -1);

    /* Identical RIP twins (e.g. inlined audio_engine tick) resolve cleanly to the shared target */
    uint8_t twins[48];
    memset(twins, 0x90, sizeof twins);
    /* Twin 1 at RVA 0x100000: 48 8B 0D 20 00 00 00 -> target = 0x100027 */
    /* Twin 2 at RVA 0x100010: 48 8B 0D 10 00 00 00 -> target = 0x100027 (same!) */
    uint8_t t1[] = { 0x48, 0x8B, 0x0D, 0x20, 0x00, 0x00, 0x00 };
    uint8_t t2[] = { 0x48, 0x8B, 0x0D, 0x10, 0x00, 0x00, 0x00 };
    memcpy(twins + 0,  t1, 7);
    memcpy(twins + 16, t2, 7);
    assert(game_sig_scan_buf(twins, sizeof twins, 0x100000ULL, "48 8B 0D ?? ?? ?? ??", SIG_RIP, 3, 7, 0, &val) == 1);
    assert(val == 0x100027ULL);

    /* New mixer/pad/text_store INI keys */
    game_sig_defaults(&o);
    assert(game_sig_parse_ini("mixer=0xDD50000\naudio_engine=0xE7C0000\npad0=0xE070000\nts_count=0xE770000\n", &o) == 4);
    assert(o.mixer_rva == 0xDD50000ULL && o.engine_rva == 0xE7C0000ULL && o.pad0_rva == 0xE070000ULL && o.ts_count == 0xE770000ULL);

    /* Dynamic cave assemblers MUST match the checked-in baseline caves byte-for-byte */
    uint8_t txt_cave[42], txt_jmp[5];
    assert(game_sig_build_txt_cave(TXT_SITE_RVA, TXT_CAVE_RVA, TXT_SLOT_RVA, 0xFD094486u, TXT_SITE_ORIG, txt_cave, txt_jmp) == 1);
    assert(memcmp(txt_cave, TXT_CAVE, sizeof TXT_CAVE) == 0);
    assert(memcmp(txt_jmp, TXT_SITE_JMP, sizeof TXT_SITE_JMP) == 0);

    uint8_t trk_cave[24], trk_jmp[5];
    assert(game_sig_build_trk_cave(TRK_SITE_RVA, TRK_CAVE_RVA, TRK_SLOT_RVA, TRK_SITE_ORIG, trk_cave, trk_jmp) == 1);
    assert(memcmp(trk_cave, TRK_CAVE, sizeof TRK_CAVE) == 0);
    assert(memcmp(trk_jmp, TRK_SITE_JMP, sizeof TRK_SITE_JMP) == 0);

    /* Relocated GTA VI 1.003 RVAs also assemble cleanly */
    assert(game_sig_build_txt_cave(0x1F80000ULL, 0x9100000ULL, 0xE900000ULL, 0xFD094486u, TXT_SITE_ORIG, txt_cave, txt_jmp) == 1);
    assert(txt_jmp[0] == 0xE9 && txt_cave[41] == 0xC3);

    /* Region- & version-aware INI lookup: offsets_<TITLEID>_<VER>.ini -> offsets_<TITLEID>.ini -> offsets.ini */
    char dir[] = "/tmp/vrfm_sig_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char p1[128], p2[128], p3[128], loaded[320];
    snprintf(p1, sizeof p1, "%s/offsets.ini", dir);
    snprintf(p2, sizeof p2, "%s/offsets_PPSA01547.ini", dir);
    snprintf(p3, sizeof p3, "%s/offsets_PPSA01547_01.003.001.ini", dir);
    FILE *f = fopen(p1, "w"); fputs("radio_obj=0x1111111\n", f); fclose(f);
    f = fopen(p2, "w"); fputs("radio_obj=0x2222222\n", f); fclose(f);
    f = fopen(p3, "w"); fputs("radio_obj=0x3333333\n", f); fclose(f);

    game_sig_defaults(&o);
    assert(game_sig_load_ini_for(dir, "PPSA01547", "01.003.001", &o, loaded, sizeof loaded) == 1);
    assert(o.radio_obj == 0x3333333ULL && strstr(loaded, "offsets_PPSA01547_01.003.001.ini"));

    game_sig_defaults(&o);
    assert(game_sig_load_ini_for(dir, "PPSA01547", "01.003.000", &o, loaded, sizeof loaded) == 1);
    assert(o.radio_obj == 0x2222222ULL && strstr(loaded, "offsets_PPSA01547.ini"));

    game_sig_defaults(&o);
    assert(game_sig_load_ini_for(dir, "PPSA29660", "01.003.001", &o, loaded, sizeof loaded) == 1);
    assert(o.radio_obj == 0x1111111ULL && strstr(loaded, "offsets.ini"));

    /* Reject path traversal in title_id */
    game_sig_defaults(&o);
    assert(game_sig_load_ini_for(dir, "../PPSA01547", "01.003.001", &o, loaded, sizeof loaded) == 1);
    assert(o.radio_obj == 0x1111111ULL);

    remove(p1); remove(p2); remove(p3); rmdir(dir);

    puts("ok: region-aware offsets.ini, AOB scanner, and dynamic cave assemblers verified byte-for-byte");
    return 0;
}
