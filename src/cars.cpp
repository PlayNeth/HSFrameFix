#include "common.h"
#include "cars.h"
#include "config.h"
#include "log.h"
#include "helpers.h"

// ---------------------------------------------------------------------------
// Cars kept out of Hot Pursuit. A car's record has a flag for it (+0x378 bit
// 0x20; the Ferraris and the Mercedes have it), read by 0x4729A0 alone
// ("and eax,0x20" at 0x4729CF). Its callers are the menus' car lists, which
// leave such a car out for a pursuit (0x474581, and 0x474F1F and 0x474F59).
// The test is made to answer "no" for every car.
// ---------------------------------------------------------------------------
void InstallPursuitCars() {
    if (!g_knownExe || !g_cfg.pursuitAnyCar) return;
    static const BYTE was[3] = { 0x83, 0xE0, 0x20 }, now[3] = { 0x83, 0xE0, 0x00 };
    bool ok = !memcmp((void*)0x4729CF, was, 3) && PatchBytes(0x4729CF, now, 3);
    Logf("pursuit: every car allowed (the Ferraris and the Mercedes too): %s\n", ok ? "on" : "patch FAILED");
}

// ---------------------------------------------------------------------------
// Room for cars with many polygons. Two sizes in the original game are too
// small for them:
//   - its heap, one block taken at startup (0x50492C: xor edx,edx / mov eax,
//     0x1A00000 / call 0x401060; 26 MB), which every loaded car's model comes
//     out of;
//   - the buffer a frame's geometry is built in (0x503F00: mov edx,0x200000 /
//     mov [eax],0x200000; 2 MB, taken from that heap by 0x510A10 and started
//     afresh each frame at 0x510A00).
// With enough polygons among the cars in a race one of the two runs out and
// the game crashes. Both sizes are plain numbers in the code and are raised
// here (heapMb, frameBufferMb). VEG's exe has sizes of its own there: its heap
// is left to it, and its frame buffer is only made larger, never smaller.
// ---------------------------------------------------------------------------
void InstallCarMemory() {
    if (!g_knownExe) return;
    if (g_cfg.heapMb > 0) {
        int mb = g_cfg.heapMb < 32 ? 32 : g_cfg.heapMb > 512 ? 512 : g_cfg.heapMb;
        static const BYTE was[7] = { 0x31, 0xD2, 0xB8, 0x00, 0x00, 0xA0, 0x01 };
        if (Rd<BYTE>(0x50492C) == 0xE8) {
            Logf("memory: the heap's size is VEG's exe's own, left alone\n");
        } else if (memcmp((void*)0x50492C, was, 7)) {
            Logf("memory: heap NOT enlarged (the game's code isn't as expected)\n");
        } else if (Rd<DWORD>(0x828820)) {
            Logf("memory: heap NOT enlarged (the game has taken it already)\n");
        } else {
            DWORD bytes = (DWORD)mb << 20;
            bool ok = PatchBytes(0x50492F, &bytes, 4);
            Logf("memory: heap %d MB (the game's own: 26): %s\n", mb, ok ? "on" : "patch FAILED");
        }
    }
    if (g_cfg.frameBufferMb > 0) {
        int mb = g_cfg.frameBufferMb < 4 ? 4 : g_cfg.frameBufferMb > 64 ? 64 : g_cfg.frameBufferMb;
        // mov edx,SIZE / mov [eax],SIZE, with the same size twice
        const BYTE* p = (const BYTE*)0x503F0E;
        DWORD has = Rd<DWORD>(0x503F0F), bytes = (DWORD)mb << 20;
        bool known = p[0] == 0xBA && p[5] == 0xC7 && p[6] == 0x00 && Rd<DWORD>(0x503F15) == has &&
                     (has == 0x200000 || has == 0x800000);
        if (!known) {
            Logf("memory: frame buffer NOT enlarged (the game's code isn't as expected)\n");
        } else if (bytes <= has) {
            Logf("memory: frame buffer left at this exe's %lu MB\n", (unsigned long)(has >> 20));
        } else if (Rd<DWORD>(0x828FD0)) {
            Logf("memory: frame buffer NOT enlarged (the game has taken it already)\n");
        } else {
            bool ok = PatchBytes(0x503F0F, &bytes, 4) && PatchBytes(0x503F15, &bytes, 4);
            Logf("memory: frame buffer %d MB (this exe's own: %lu): %s\n", mb, (unsigned long)(has >> 20),
                 ok ? "on" : "patch FAILED");
        }
    }
}
