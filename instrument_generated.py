"""Apply the trace list to an already generated build without rerunning lifting."""
import json
import re
from pathlib import Path

project = Path(__file__).resolve().parent
addresses = [int(value, 0) for value in json.loads((project / "trace-functions.json").read_text())]
found = set()

# The retail LevelScreen has 21 inline 0x30-byte level records at +0x78.
# Two recovered levels need two more records. These exact offsets were audited
# across the pinned class methods (ECF60..EE58F): all are fields after the
# record array, apart from the factory allocation size 0x750. No stack offset
# or base-class field uses them. Keep the native record order and menu masks.
level_screen_fields = {
    0x468, 0x46C, 0x470, 0x474, 0x478, 0x47C, 0x480, 0x484, 0x488,
    0x48C, 0x490, 0x4D0, 0x6B4, 0x6B8, 0x6BC, 0x740, 0x744, 0x748,
    0x74C, 0x750,
}
level_screen_seen = set()


def expand_level_screens(text):
    marker = '/* CTTR LevelScreen capacity 23 v1 */'
    signatures = list(re.finditer(r'void sub_([0-9A-F]{8})(?:_gen)?\(void\)\n\{', text))
    for match in reversed(signatures):
        address = int(match[1], 16)
        if not 0x000ECF60 <= address < 0x000EE590:
            continue
        level_screen_seen.add(address)
        start = match.start()
        end = text.find('\n/**', start)
        if end < 0:
            end = len(text)
        body = text[start:end]
        if marker in body:
            continue
        if address == 0x000ED7B0:
            assert body.count('PUSH32(esp, 0x750);') == 1, 'LevelScreen factory changed'
        body = re.sub(r'\b0x([0-9A-F]+)\b',
                      lambda token: f'0x{int(token[1],16)+0x60:X}'
                      if int(token[1],16) in level_screen_fields else token[0], body)
        body = body.replace('\n{', '\n{\n    ' + marker, 1)
        if address == 0x000ECF60:
            # AddLevel previously had no guard against overwriting its fields.
            body = body.replace('loc_000ECF60: ;',
                'loc_000ECF60: ;\n'
                '    if (MEM32(g_ecx + 0x4CC) >= 23) { g_esp += 24; return; }')
        if address in (0x000ED480, 0x000EE2F0):
            destination = '000ED4CD' if address == 0x000ED480 else '000EE397'
            branch = f'if (CMP_EQ(_fa, _fb)) goto loc_{destination};'
            assert body.count(branch) == 2, f'Level exclusion branches changed: {address:X}'
            body = body.replace(branch,
                f'if (CMP_EQ(_fa, _fb) && !cttr_content_enabled()) goto loc_{destination};')
        if address == 0x000ED480:
            body = body.replace(marker, marker + '\n    uint32_t cttr_level_screen = g_ecx;', 1)
            epilogue = 'esp += 4; return; /* ret */'
            assert body.count(epilogue) == 2, 'Level availability epilogues changed'
            body = body.replace(epilogue,
                'cttr_content_unlock_level_records(cttr_level_screen);\n    ' + epilogue)
        if address == 0x000EE490:
            for offset in ('3A4', '224'):
                write = f'MEM8(esi + 0x{offset}) = LO8(ebx);'
                assert body.count(write) == 1, 'Level activation exclusion changed'
                body = body.replace(write, 'if (!cttr_content_enabled()) ' + write)
        text = text[:start] + body + text[end:]
    if 'cttr_content_unlock_level_records(cttr_level_screen);' in text:
        declaration = 'extern int cttr_content_enabled(void);'
        helper = '''static void cttr_content_unlock_level_records(uint32_t screen)
{
    if (!cttr_content_enabled()) return;
    uint32_t count = MEM32(screen + 0x4CC);
    if (count > 23) return;
    uint32_t game_type = MEM32(0x34A880);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t record = screen + 0x78 + i * 0x30;
        if (cttr_content_level_available((const char *)XBOX_PTR(record)))
            MEM8(record + 0x2C) = MEM32(record + 0x24) == game_type;
    }
}
'''
        # Refresh this helper independently of the one-time layout marker so
        # a previously instrumented build receives later eligibility fixes.
        helper_pattern = r'static void cttr_content_unlock_level_records\(uint32_t screen\)\n\{[\s\S]*?^\}\n'
        if re.search(helper_pattern, text, flags=re.MULTILINE):
            text, count = re.subn(helper_pattern, lambda _: helper, text, flags=re.MULTILINE)
            assert count == 1, 'Duplicate content level helpers'
        else:
            declarations = ('extern int cttr_content_enabled(void);\n'
                            'extern int cttr_content_level_available(const char *name);\n')
            assert declaration not in text, 'Content helper declarations without helper'
            text = text.replace('#include <math.h>', '#include <math.h>\n' + declarations + helper, 1)
    return text


def enable_transfer_vehicles(text):
    signature = 'void sub_000E6EC0(void)\n{'
    start = text.find(signature)
    if start < 0:
        return text
    end = text.find('\n/**', start)
    if end < 0:
        end = len(text)
    body = text[start:end]
    marker = '/* CTTR transfer vehicle entitlement v1 */'
    if marker not in body:
        # Both original single-player and multiplayer entitlement passes join
        # here before they choose a character's first available vehicle.
        label = 'loc_000E75BD: ;'
        assert body.count(label) == 1, 'CharacterScreen availability join changed'
        body = body.replace(label, label + '''
    /* CTTR transfer vehicle entitlement v1 */
    if (cttr_content_enabled()) {
        uint32_t cttr_car_count = MEM32(edi + 0x6F8);
        if (cttr_car_count <= 30) for (uint32_t i = 0; i < cttr_car_count; i++) {
            uint32_t record = edi + 0x3B0 + i * 0x1C;
            if (cttr_content_vehicle_available((const char *)XBOX_PTR(record + 4)))
                MEM8(record + 0x19) |= 1;
        }
    }
''')
        text = text[:start] + body + text[end:]
    declaration = 'extern int cttr_content_vehicle_available(const char *name);'
    if declaration not in text:
        text = text.replace('#include <math.h>', '#include <math.h>\n'
            'extern int cttr_content_enabled(void);\n' + declaration, 1)
    return text


for path in (project / "src/recomp/gen").glob("recomp_*.c"):
    text = original = path.read_text(encoding="utf-8")
    text = expand_level_screens(text)
    text = enable_transfer_vehicles(text)
    if (project / "src/fiber_bridge.c").exists():
        for address in (0x002063EA, 0x002063D7, 0x002550B0, 0x0020CAB0, 0x002B2B14,
                        0x0014FDB0, 0x001A4DB0, 0x0024CB10, 0x001542E0,
                        0x002B2AB2, 0x002B2B08, 0x00280990, 0x002809B2, 0x0028441A,
                        0x001F9A1F,
                        0x000F32A0, 0x0010E940, 0x000F30C0, 0x0010E800,
                        0x000F31B0, 0x0010EE40, 0x0003E130,
                        0x000F3270, 0x0010E910, 0x0019CB00, 0x00159590,
                        0x00156EE0, 0x00101900, 0x0003A710, 0x0003A6E0,
                        0x0003A8F0, 0x0003A920, 0x0003AB50,
                        0x0011C840, 0x0011C890, 0x0011C930, 0x0011C9B0,
                        0x0011CAD0, 0x0011CC00, 0x0011CCB0,
                        0x00109750, 0x001097E0, 0x00034650, 0x002B86CE):
            signature = f"void sub_{address:08X}(void)\n{{"
            text = text.replace(signature, f"void sub_{address:08X}_gen(void)\n{{")
    # Common park scripts request VSYNC_ABOVE_30. Remove that console-only
    # wait in EndFrame; logical sync state and native DXGI VSync stay intact.
    if 'void sub_0019CB00_gen(void)' in text:
        read = 'ecx = MEM32(0x325F88);'
        replacement = read + ' if (ecx == 2) ecx = 0; /* PC park frame unlock */'
        if replacement not in text:
            assert text.count(read) == 1
            text = text.replace(read, replacement)
    # These two original XDK loops poll the same PFIFO cache-flush request bit.
    # Yield only on a taken backedge; the original MMIO test still decides
    # completion. This prevents a host core spinning for the whole GPU batch.
    for label in (0x00254F80, 0x00254FD0):
        branch = f"if (TEST_NZ(_fa, _fb)) goto loc_{label:08X};"
        replacement = (f"if (TEST_NZ(_fa, _fb)) {{ cttr_gpu_poll_wait(); "
                       f"goto loc_{label:08X}; }}")
        if branch in text:
            text = text.replace(branch, replacement)
        if replacement in text and "extern void cttr_gpu_poll_wait(void);" not in text:
            text = text.replace('#include <math.h>', '#include <math.h>\nextern void cttr_gpu_poll_wait(void);')
    # The guest allocator reads both sizes at device creation. Adjust them
    # before it allocates DMA storage or computes the fence-ring capacity.
    entry = 'loc_0024C966: ;'
    tune = 'cttr_gpu_tune_push_buffer(&MEM32(0x260564), &MEM32(0x260560));'
    if entry in text and tune not in text:
        text = text.replace(entry, entry + '\n    ' + tune)
        text = text.replace('#include <math.h>', '#include <math.h>\n'
                            'extern void cttr_gpu_tune_push_buffer(volatile uint32_t *, volatile uint32_t *);')
    allocation = 'loc_00254CA3: ;'
    retry = ('if (!eax && cttr_gpu_restore_push_buffer(&MEM32(0x260564), &MEM32(0x260560))) { '
             'ecx = esi; POP32(esp, esi); goto loc_00254C90; }')
    if allocation in text and retry not in text:
        text = text.replace(allocation, allocation + '\n    ' + retry)
        text = text.replace('#include <math.h>', '#include <math.h>\n'
                            'extern int cttr_gpu_restore_push_buffer(volatile uint32_t *, volatile uint32_t *);')
    # The original kickoff writes DMA_PUT only after its flush completes.
    # Notify the host executor after that real write; GET/fences remain owned
    # by command execution, and no guest-visible completion is synthesized.
    kickoff = text.find('void sub_00254F90(void)\n{')
    if kickoff >= 0:
        end = text.find('\n/**', kickoff)
        if end < 0:
            end = len(text)
        body = text[kickoff:end]
        write = 'MEM32(ecx + 0x40) = edx;'
        if write in body and 'xbox_Nv2aWake();' not in body:
            assert body.count(write) == 1
            body = body.replace(write, write + ' xbox_Nv2aWake();')
            text = text[:kickoff] + body + text[end:]
        if 'extern void xbox_Nv2aWake(void);' not in text:
            text = text.replace('#include <math.h>', '#include <math.h>\nextern void xbox_Nv2aWake(void);')
    for address in addresses:
        signature = f"void sub_{address:08X}(void)\n{{"
        trace = f'RECOMP_TRACE_ENTER("sub_{address:08X}", 0x{address:08X});'
        if signature in text:
            found.add(address)
            if trace not in text:
                text = text.replace(signature, signature + "\n    " + trace)
    if text != original:
        path.write_text(text, encoding="utf-8")
        print("Added entry traces:", path.name)
assert len(found) == len(addresses), f"Missing trace functions: {set(addresses) - found}"
assert {0x000ECF60, 0x000ED480, 0x000ED7B0, 0x000EE2F0, 0x000EE490} <= level_screen_seen, 'Missing LevelScreen methods'
