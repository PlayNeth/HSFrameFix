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
// Every car and track in Single Race and Hot Pursuit (unlockQuickRace, as
// PUFrameFix's). The game mode is [0x7C4BF4]: 0 single race, 3 hot pursuit,
// 1 knockout, 2 tournament (the menus' table at 0x5B3898), 4 career.
//  - Bonus cars: 0x4737A0 answers whether a car is still locked (a bonus car,
//    +0x378 bit 1, whose award bit in [0x7C480C] isn't set). The menus' car
//    lists grey such a car out with it. In the two quick modes it now answers
//    "no".
//  - Bonus tracks: the track menu (0x49342A) enables tracks 7 to 18 only when
//    their bit in [0x7C4810] is set (0x493A94), the bits the pursuits award.
//    In the two quick modes it reads them all as set.
// Nothing is written to the award bits, so tournaments, knockouts, the career
// and the save are left as they are.
// ---------------------------------------------------------------------------
extern "C" void QuickCarLockStub();
extern "C" void QuickTrackBitsStub();
asm(".text\n"
    ".globl _QuickCarLockStub\n"
    "_QuickCarLockStub:\n"                     // 0x4737A0, eax = the car; eax = 1 if it's locked
    "    cmpl $0, 0x7C4BF4\n"
    "    je 1f\n"
    "    cmpl $3, 0x7C4BF4\n"
    "    je 1f\n"
    "    pushl %ebp\n"                          // (the game's own first instructions)
    "    movl %esp, %ebp\n"
    "    subl $4, %esp\n"
    "    pushl $0x4737A6\n"
    "    ret\n"
    "1:  xorl %eax, %eax\n"
    "    ret\n"
    ".globl _QuickTrackBitsStub\n"
    "_QuickTrackBitsStub:\n"                   // 0x493A94: mov esi,[0x7C4810] (no flags read after)
    "    movl 0x7C4810, %esi\n"
    "    cmpl $0, 0x7C4BF4\n"
    "    je 1f\n"
    "    cmpl $3, 0x7C4BF4\n"
    "    jne 2f\n"
    "1:  orl $0x7FF80, %esi\n"                 // (tracks 7 to 18)
    "2:  ret\n");
void InstallQuickRaceUnlock() {
    if (!g_knownExe || !g_cfg.unlockQuickRace) return;
    static const BYTE carWas[6] = { 0x55, 0x89, 0xE5, 0x83, 0xEC, 0x04 };       // push ebp / mov ebp,esp / sub esp,4
    static const BYTE trackWas[6] = { 0x8B, 0x35, 0x10, 0x48, 0x7C, 0x00 };     // mov esi,[0x7C4810]
    if (memcmp((void*)0x4737A0, carWas, 6) || memcmp((void*)0x493A94, trackWas, 6)) {
        Logf("quick race: every car and track NOT unlocked (the game's code isn't as expected)\n");
        return;
    }
    static const BYTE nop = 0x90;
    bool ok = PatchRel32(0x4737A0, 0xE9, (void*)&QuickCarLockStub) && PatchBytes(0x4737A5, &nop, 1) &&
              PatchRel32(0x493A94, 0xE8, (void*)&QuickTrackBitsStub) && PatchBytes(0x493A99, &nop, 1);
    Logf("quick race: every car and track in Single Race and Hot Pursuit (tournaments, knockouts and the career unchanged): %s\n",
         ok ? "on" : "patch FAILED");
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
