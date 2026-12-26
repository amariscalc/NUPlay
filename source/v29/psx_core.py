#!/usr/bin/env python3
"""NUPlay: small exact-text changes to PCSX-ReARMed (libretro/pcsx_rearmed, GPL-2.0) for NUPlay's PlayStation front end.

  python3 psx_core.py <pcsx_rearmed checkout>

- The dynamic recompiler on Switch 2 (kaiHEN). libounce's Jit API keeps the code mapped and writes into a staging copy;
  jitTransitionToExecutable sends the whole staging copy (16 MB here) to RO each time. The recompiler makes that call after
  every block it writes, so with NUPLAY_KAIHEN_JIT only the bytes just written are sent (kaihenJitPublishRanges, libkaihen),
  which also invalidates them in this thread's instruction cache. Without kaiHEN's backend the original calls stay.
- NUPLAY_FRONTEND: when the front end found no JIT (nuplay_psx_no_jit), the interpreter is used from the start, as the
  core would otherwise make its recompiler first (and with no JIT, write through a null pointer).
Each change must match exactly once; a second run is refused, so a changed upstream is noticed instead of patched wrongly.
"""
import os
import sys

MARK = 'NUPLAY_'

EDITS = {
    'libpcsxcore/new_dynarec/new_dynarec.c': [
        ('#ifdef HAVE_LIBNX\n#include <switch.h>\nstatic Jit g_jit;\n#endif\n',
         '#ifdef HAVE_LIBNX\n#include <switch.h>\nstatic Jit g_jit;\n#ifdef NUPLAY_KAIHEN_JIT\n#include <kaihen.h>\n#endif\n#endif\n'),
        ('static void mprotect_w_x(void *start, void *end, int is_x)\n{\n',
         '#ifdef NUPLAY_KAIHEN_JIT\n'
         '// NUPlay: kaiHEN keeps the code mapped and the writes in a staging copy (rw_addr != src_addr): only what was just\n'
         '// written is sent to the code (and invalidated for this thread), instead of the whole cache each time.\n'
         'static int nuplay_jit_failed;\n'
         'static void nuplay_jit_publish(void *start, void *end)\n'
         '{\n'
         '  uintptr_t s = (uintptr_t)start, e = (uintptr_t)end;\n'
         '  uintptr_t rw = (uintptr_t)g_jit.rw_addr, rx = (uintptr_t)g_jit.rx_addr, size = g_jit.size;\n'
         '  uintptr_t base = (s >= rw && s < rw + size) ? rw : (s >= rx && s < rx + size) ? rx : 0;\n'
         '  KaihenJitRange range;\n'
         '  Result rc;\n'
         '  if (!base || e <= s) {\n'
         '    if (!nuplay_jit_failed++) SysPrintf("nuplay jit: a range outside the cache: %p-%p\\n", start, end);\n'
         '    return;\n'
         '  }\n'
         '  s -= base; e -= base;\n'
         '  s &= ~(uintptr_t)3; e = (e + 3) & ~(uintptr_t)3;\n'
         '  if (e > size) e = size;\n'
         '  range.offset = s;\n'
         '  range.size = e - s;\n'
         '  rc = kaihenJitPublishRanges(&g_jit, &range, 1);\n'
         '  if (R_FAILED(rc) && !nuplay_jit_failed++) SysPrintf("nuplay jit: publish failed: %08x\\n", rc);\n'
         '}\n'
         '#endif\n'
         'static void mprotect_w_x(void *start, void *end, int is_x)\n{\n'),
        ('  #elif defined(HAVE_LIBNX)\n  Result rc;\n  // check to avoid the full flush in jitTransitionToExecutable()\n',
         '  #elif defined(HAVE_LIBNX)\n  Result rc;\n'
         '  #ifdef NUPLAY_KAIHEN_JIT\n'
         '  if (g_jit.type == JitType_SetProcessMemoryPermission && g_jit.rw_addr != g_jit.src_addr) {\n'
         '    if (is_x)\n'
         '      nuplay_jit_publish(start, end);\n'
         '    return;\n'
         '  }\n'
         '  #endif\n'
         '  // check to avoid the full flush in jitTransitionToExecutable()\n'),
    ],
    'frontend/libretro.c': [
        ('   ret = emu_core_preinit();\n',
         '   ret = emu_core_preinit();\n'
         '#ifdef NUPLAY_FRONTEND\n'
         '   { extern int nuplay_psx_no_jit; if (nuplay_psx_no_jit) Config.Cpu = CPU_INTERPRETER; }\n'
         '#endif\n'),
        ('      else if (strcmp(var.value, "enabled") == 0)\n         Config.Cpu = CPU_DYNAREC;\n',
         '      else if (strcmp(var.value, "enabled") == 0)\n         Config.Cpu = CPU_DYNAREC;\n'
         '#ifdef NUPLAY_FRONTEND\n'
         '      { extern int nuplay_psx_no_jit; if (nuplay_psx_no_jit) Config.Cpu = CPU_INTERPRETER; }\n'
         '#endif\n'),
    ],
}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = sys.argv[1]
    for name, edits in EDITS.items():
        path = os.path.join(root, name)
        text = open(path, encoding='utf-8').read()
        if MARK + 'KAIHEN_JIT' in text or MARK + 'FRONTEND' in text:
            sys.exit(f'{name}: already changed for NUPlay')
        for old, new in edits:
            n = text.count(old)
            if n != 1:
                sys.exit(f'{name}: expected the text once, found it {n} times:\n{old}')
            text = text.replace(old, new)
        open(path, 'w', encoding='utf-8').write(text)
        print(f'psx_core: {name}: {len(edits)} change(s)')


if __name__ == '__main__':
    main()
