"""Run the packaged ARM engine and foreground loader. Only SD and UI are mocked.
Requires unicorn and pyelftools. Run after building both i.MX packages.
"""
import hashlib
import math
import os
import struct
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0,
                               UC_ARM_REG_S0, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M7)


def plugin_ids():
    return [*range(5, 13 if 'PSYN_SDK_DIR' in os.environ else 11), 14]


def word(n):
    return struct.pack('<I', n)


def run(folder, step_case=None):
    arm = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    arm.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
    for start, size in [(0, 0x20000), (0x20000000, 0x40000), (0x20200000, 0x80000),
                        (0x60000000, 0x200000), (0x80000000, 0x2000000)]:
        arm.mem_map(start, size)
    arm.mem_map(0xe0001000, 0x1000)  # DWT counter is stationary under Unicorn
    arm.mem_map(0xe000e000, 0x1000)
    with (folder / 'composer.elf').open('rb') as f:
        elf = ELFFile(f)
        syms = {s.name: s['st_value'] for s in elf.get_section_by_name('.symtab').iter_symbols()}
        synth_stride = elf.get_section_by_name('.symtab').get_symbol_by_name('synths')[0]['st_size'] // 9
        for sec in elf.iter_sections():
            if sec['sh_flags'] & 2 and sec['sh_type'] != 'SHT_NOBITS':
                arm.mem_write(sec['sh_addr'], sec.data())

    def call(fn, *args):
        for i, val in enumerate(args):
            arm.reg_write(UC_ARM_REG_R0 + i, val)
        arm.reg_write(UC_ARM_REG_SP, 0x2003ffc0)
        arm.reg_write(UC_ARM_REG_LR, 0x601ff001)
        arm.emu_start(syms[fn] | 1, 0x601ff000, count=20000000)
        assert arm.reg_read(UC_ARM_REG_PC) == 0x601ff000, fn
        return arm.reg_read(UC_ARM_REG_R0)

    chosen, reads = set(), []
    def check_allocation(cpu, addr, size, user):
        assert any(cpu.mem_read(syms['building'], 4)), "allocation after publication"

    addr = syms['allocate'] & ~1
    arm.hook_add(UC_HOOK_CODE, check_allocation, begin=addr, end=addr)
    mode = 'missing'

    def hook(cpu, addr, size, user):
        if addr == syms['ui_sound_engine_chosen'] & ~1:
            result = int(cpu.reg_read(UC_ARM_REG_R0) in chosen)
        else:
            path, dst, cap = [cpu.reg_read(UC_ARM_REG_R0+i) for i in (1, 2, 3)]
            name = bytes(cpu.mem_read(path, 64)).split(b'\0')[0].decode()
            reads.append(name)
            result = 1
            if mode != 'missing':
                if name.endswith('.PSY'):
                    directory = 'PSYN_SDK_DIR' if Path(name).stem in ('CHIP', 'SINE') else 'PSYN_DIR'
                    data = (Path(os.environ[directory]) / (Path(name).stem + '.psyn')).read_bytes()
                else:
                    data = (folder / name).read_bytes()
                assert len(data) <= cap
                if mode == 'corrupt':
                    data = data[:-1] + bytes([data[-1] ^ 1])
                cpu.mem_write(dst, data)
                got, = struct.unpack('<I', cpu.mem_read(cpu.reg_read(UC_ARM_REG_SP), 4))
                cpu.mem_write(got, word(len(data)))
                result = 0
        cpu.reg_write(UC_ARM_REG_R0, result)
        cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

    for name in ('fat32_read_file', 'ui_sound_engine_chosen'):
        addr = syms[name] & ~1
        arm.hook_add(UC_HOOK_CODE, hook, begin=addr, end=addr)
    engine, cfg, left, right = syms['g_engine'], 0x81ff0000, 0x81ff1000, 0x81ff2000
    arm.mem_write(syms['g_sd_mount_result'], word(0))
    call('psyn_register')
    call('engine_config_defaults', cfg)
    arm.mem_write(cfg, struct.pack("<H", 48))
    assert call("engine_init", engine, cfg) == 0

    def service():
        call('app_modules_service')
        return int.from_bytes(arm.mem_read(syms['resident'], 4), 'little')

    def note():
        arm.reg_write(UC_ARM_REG_S0, 0x3f800000)
        return call('engine_note_on', engine, 0, 60)

    pcm = hashlib.sha256()

    def render():
        call('engine_render', engine, left, right, 512)
        for channel in (left, right):
            pcm.update(arm.mem_read(channel, 2048))
        samples = struct.unpack('<512f', arm.mem_read(left, 2048))
        assert all(map(math.isfinite, samples))
        return max(map(abs, samples))

    ctx = syms['g_ui_ctx']
    project = call('proj_get')
    call('proj_init', project)
    arm.reg_write(UC_ARM_REG_S0, struct.unpack('<I', struct.pack('<f', 44100))[0])
    call('mod_init', 1)
    arm.mem_write(ctx, word(project))
    def measure(name, work=render):
        # Instruction count includes the Moth mixer. This is a reproducible
        # comparison of work, not a cycle or memory-latency estimate.
        if not os.environ.get("MOTH_COUNT_INSTRUCTIONS"):
            return
        instructions = 0

        def count(cpu, address, size, user):
            nonlocal instructions
            instructions += 1

        hook_id = arm.hook_add(UC_HOOK_CODE, count)
        try:
            work()
        finally:
            arm.hook_del(hook_id)
        assert instructions > 0
        if name is None:
            return instructions
        print(folder.name, name, instructions, 'ARM instructions', flush=True)

    def read_word(at):
        return int.from_bytes(arm.mem_read(at, 4), 'little')

    def synth_address(idx):
        return syms['synths'] + (idx - 5 - (idx > 13)) * synth_stride

    if step_case:
        # Real encoder dispatch -> session clip -> STEP -> lookahead FIFO ->
        # audio drain -> plugin MIDI callback and rendered stereo samples.
        idx, velocity = step_case
        mode = 'valid'
        chosen.add(0)
        call('engine_set_type', engine, 0, idx)
        assert service() == 1 << idx
        cap = arm.mem_read(syms['engine_module_voice_limit'] + idx, 1)[0]
        assert cap == (1 if idx == 10 else 8), (idx, cap)
        if velocity is None:
            # Explicitly remove CPU admission as a variable for this pool test.
            arm.mem_write(engine + 2, b'\xff\xff')
            idle = measure(None)
            for voices in range(1, cap + 1):
                arm.reg_write(UC_ARM_REG_S0, 0x3f800000)
                assert call('engine_note_on', engine, 0, 59 + voices) == 0
                assert render() > 0
                assert call('engine_active_voices', engine) == voices
                if idle and voices in (1, 4, cap):
                    cost = (measure(None) - idle) / (512 * voices)
                    weight = call('engine_voice_weight_sum', engine) // voices
                    print(folder.name, reads[-1], voices, 'voices',
                          round(cost, 2), 'instructions/frame/voice, weight', weight)
            return
        la, session = syms['g_la'], syms['g_ses']
        call('seq_config_defaults', cfg)
        assert call('seq_la_init', la, cfg) == 0
        sp = call('step_play_global')
        call('step_play_init', sp)
        call('ses_init', session)
        call('proj_set_session', session)
        call('step_lane_init')
        pat = call('u2_active_pattern', 0)
        call('step_lane_enter', 0, pat)
        stack = 0x2003ffc0
        arm.mem_write(stack, word(0))
        assert call('step_lane_tap', 0, pat, 0, 0) == 1
        gesture = 0x81ff3800
        arm.mem_write(gesture, bytes(64))

        def pad(down, ms):
            arm.mem_write(stack, struct.pack('<7I', 0, down, ms, 0, 0, 0, 0))
            assert call('step_lane_pad', gesture, 0, pat, 0) == 0

        pad(1, 100)

        def turn(knob, delta):
            assert call('u1_knob_mode_turn', knob, delta & 0xffffffff, 0) == 1

        # First member of synth_t is the v1 API. Its sixth entry is
        # voice_on_midi_event. Count hits inside the actual loaded module.
        api = read_word(synth_address(idx))
        midi = read_word(api + 5 * 4) & ~1
        hits = []

        def observe(cpu, addr, size, user):
            ev = cpu.mem_read(cpu.reg_read(UC_ARM_REG_R0 + 2), 4)
            if ev[0] == 4:
                hits.append((ev[2], ev[3]))

        arm.hook_add(UC_HOOK_CODE, observe, begin=midi, end=midi)
        turn(1, velocity - 100)
        turn(5, 1)
        pad(0, 200)  # a fast edit must not erase the step
        call('seq_start', la)
        call('ses_transport_start', session, 0)
        call('ses_transport_tick', session, 0)
        call('step_play_start', sp, la, project, 0)
        drain = 0x81ff3000
        arm.mem_write(drain, word(engine) + word(syms['g_out_state']))

        windows = {}
        def tick(t):
            arm.mem_write(stack, word(t))
            call('step_play_run', sp, la, project, t)
            arm.mem_write(stack, word(256) + word(0))
            call('seq_la_drain_cb', la, t, syms['drain_apply'] | 1, drain)
            call('engine_render', engine, left, right, 224)
            samples = struct.unpack('<448f', arm.mem_read(left, 896) + arm.mem_read(right, 896))
            assert all(map(math.isfinite, samples))
            # End of each tick excludes the short edge fade. A real
            # attack is audible in both the MIDI trace and the PCM energy.
            windows[t] = sum(x*x for x in samples[128:224] + samples[352:])
            assert call('engine_active_voices', engine) <= 1, (idx, t)
            return sum(x*x for x in samples)

        energy = sum(tick(t) for t in range(1, 9))
        if velocity != 127:
            return energy
        for t in range(9, 25):
            tick(t)
        assert hits == [(60, 127)] * 2, (idx, hits)
        # Change a selected step on the fly. Advance across empty columns
        # without rendering the long release, stressing shared voice limits.
        pad(1, 500)
        turn(0, 1)
        turn(1, -57)
        turn(5, 6)
        pad(0, 1200)  # edited hold releases without latching
        for t in range(32, 384, 8):
            arm.mem_write(stack, word(t))
            call('step_play_run', sp, la, project, t)
        for t in range(384, 406):
            tick(t)
        assert hits[2:] == [(61, 70)] * 8, (idx, hits)
        for t in range(385, 400, 2):
            assert windows[t] > 1e-6, (idx, t, windows[t])
            if t < 399:
                assert windows[t + 1] < min(windows[t], windows[t + 2]) * .01, (idx, t, windows)
        assert windows[400] > 0, (idx, 'last release truncated')
        return energy

    track_ptr = call('ui_sound_track_of', ctx)
    assert track_ptr
    call('ui_sound_set_preset_chosen', 0, 1)

    meta = set()
    def remember(cpu, addr, size, user):
        meta.add(cpu.reg_read(UC_ARM_REG_R0 + 1))
    addr = syms['metadata'] & ~1
    arm.hook_add(UC_HOOK_CODE, remember, begin=addr, end=addr)

    def controls(idx):
        arm.mem_write(track_ptr, bytes([idx, idx]))
        assert call('ui_sound_engine_type_of', ctx) == idx
        pages = call('ui_sound_page_count', ctx)
        cells = {}
        for bank in range(pages - 1):
            for knob in range(15):
                pid = call('ui_sound_cell_param', ctx, bank, knob)
                if pid < 128:
                    assert pid not in cells and knob not in (0, 5)
                    cells[pid] = (bank + 1, knob)
        if idx == 13:
            assert cells == {0: (1, 1), 1: (1, 2)}, (cells, pages, call("engine_type_count"))
        else:
            n = call('psyn_control_count', idx)
            assert set(cells) == meta and max(meta) < n
            count = call('mod_dest_count', idx) - 10  # mix and effects
            assert count == (24, 20, 26, 35, 34, 37, 22, 4, None, 35)[idx-5], (idx, count)
            ids = set()
            for lane in range(count):
                dest = call('mod_dest_id', idx, lane)
                assert call('mod_dest_index', idx, dest) == lane
                pid = dest if dest < 37 else dest - 78 + 37
                assert pid in cells and pid not in ids
                ids.add(pid)
                name = call('mod_dest_name', idx, lane)
                assert bytes(arm.mem_read(name, 1)) not in (bytes(1), b'-')
            if idx == 10:
                assert {49, 54, 59, 64, 69, 74, 79, 81, 82, 83} <= ids
            assert call('mod_dest_id', idx, count) == 64
            meta.clear()
            print(idx, len(cells), 'controls on', pages - 2, 'pages')
        if cells and max(cells) >= 37:
            pid = max(cells)
            page, knob = cells[pid]
            arm.mem_write(ctx + 44, word(page))
            assert call('ui_sound_knob', ctx, knob, 1, 0)
            call('ui_sound_value', ctx, pid)
            expected = arm.reg_read(UC_ARM_REG_S0)
            assert expected != 0, (pid, page, knob)
            if idx == 10:
                # PERC's last control is beyond both the engine parameter
                # table and the project float array. Save and reload P2TR.
                buf = syms['g_project']
                used = call('project_file_save', engine, project, buf, 0xc0000)
                assert 0 < used < 0xc0000
                call('proj_init', project)
                assert 0 < call('project_file_load', engine, project, buf, used) < 0x80000000
                call('ui_sound_value', ctx, pid)
                assert arm.reg_read(UC_ARM_REG_S0) == expected

    def import_patches(idx, synth):
        if not ({'PATCH_ZIP', 'PATCH_DIR'} & os.environ.keys()):
            return
        import zipfile
        from contextlib import nullcontext
        raw, params, extra = 0x81ff3000, 0x81ff8000, 0x81ff8100
        root = os.environ.get('PATCH_DIR')
        with (nullcontext() if root else zipfile.ZipFile(os.environ['PATCH_ZIP'])) as archive:
            if root:
                paths = sorted(p for p in (Path(root) / synth).rglob('*')
                               if p.suffix.lower() == '.patch' and not p.name.startswith('.'))
            else:
                paths = [p for p in archive.namelist() if p.startswith(synth + '/') and
                         p.endswith('.patch') and not Path(p).name.startswith('.')]
            changed = extended = False
            for path in paths:
                data = path.read_bytes() if root else archive.read(path)
                assert len(data) < 16384
                arm.mem_write(raw, data)
                arm.mem_write(0x2003ffc0, word(extra))
                assert call('psyn_import', idx, raw, len(data), params) == 0, path
                values = struct.unpack('<37f', arm.mem_read(params, 148))
                tail = struct.unpack('<64h', arm.mem_read(extra, 128))
                assert all(-1 <= v <= 1 for v in values)
                changed |= any(values)
                extended |= any(tail)
            if paths:
                print(synth, len(paths), 'patches decoded')
                assert changed
                if synth in ('VAP', 'WTFM'):
                    assert extended
                for j, v in enumerate(values):
                    arm.reg_write(UC_ARM_REG_S0, struct.unpack('<I', struct.pack('<f', v))[0])
                    call('engine_param', engine, 0, j)
                call('app_patch_extra', 0, idx, extra)
                call('engine_flush_params', engine)

    if os.environ.get("MOTH_COUNT_INSTRUCTIONS"):
        # Give the directory walker a Thumb return-success stub. Feed the
        # actual index callback a full bank, then time cached navigation.
        backend = 0x81ffb000
        arm.mem_write(backend, bytes(12) + word(backend + 33) + bytes(4))
        arm.mem_write(backend + 32, bytes.fromhex("00207047"))
        call("preset_lib_set_fs", backend)
        call("ui_sound_preset_carousel_count", 0)
        for i in reversed(range(512)):
            arm.mem_write(backend + 64, f"Moth/Presets/WT/Factory/{i:03}.MPR".encode() + bytes(1))
            call("visit", backend + 64)
        def navigate():
            assert call("ui_sound_preset_carousel_count", 0) == 577
            assert call("ui_sound_preset_carousel_slot", 0, 512) == 511
        measure("preset count + last factory slot", navigate)
        call("preset_lib_set_fs", 0)
        measure("empty engine", lambda: call("engine_render", engine, left, right, 512))

    assert service() == 0 and not reads
    for mode in ('missing', 'corrupt'):
        chosen.add(0)
        assert service() == 0 and note() == 0xffffffff
        assert service() == 0
        chosen.clear()
        assert service() == 0
    assert len(reads) == 2
    mode = 'valid'
    chosen.update((0, 1))
    assert service() == 1 and len(reads) == 3
    assert note() != 0xffffffff and render() > 0
    measure('WT')
    assert call('app_modules_preload', 2) == 0
    arm.mem_write(syms['g_cue_ready'], b'\x01')
    assert service() == 3 and len(reads) == 4
    arm.mem_write(syms['g_cue_ready'], b'\x00')
    call('engine_set_type', engine, 0, 1)
    call('engine_set_type', engine, 1, 1)
    assert service() == 3 and len(reads) == 4
    assert note() != 0xffffffff
    render()
    assert service() == 2 and render() > 0
    measure('FM')
    # Invalid files must fail before jumping to any entry point.
    arm.mem_write(left, b'PSYN' + bytes(124))
    assert call('psyn_install', 5, left, 128) == 0xffffffff
    assert call('psyn_install', 5, left, 8) == 0xffffffff
    if 'PSYN_DIR' in os.environ:
        chosen.remove(1)
        for idx in plugin_ids():
            call('engine_set_type', engine, 0, idx)
            assert service() & (1 << idx), reads
            render()
            assert service() == (1 << idx)
            controls(idx)
            import_patches(idx, Path(reads[-1]).stem)
            assert note() != 0xffffffff
            peak = max(render() for _ in range(4))
            print(folder.name, reads[-1], peak, flush=True)
            assert peak > 0
            measure(Path(reads[-1]).stem + ' 512 frames')
            if idx == 14:
                # Simulate a held voice falling idle for four plugin blocks.
                # Observe the real API callbacks and then let it wake again.
                api = read_word(synth_address(idx))
                audio, active, tick = [read_word(api + 4*i) & ~1 for i in (7, 10, 17)]
                calls = []
                def observe_idle(cpu, addr, size, user):
                    if addr == active:
                        cpu.reg_write(UC_ARM_REG_R0, 0)
                        cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))
                    else:
                        calls.append(addr)
                hooks = [arm.hook_add(UC_HOOK_CODE, observe_idle, begin=a, end=a)
                         for a in (audio, active, tick)]
                render()
                assert calls == [tick] * 4, calls
                for h in hooks:
                    arm.hook_del(h)
                assert render() > 0
                print('PHZ slot bytes', read_word(synth_address(idx) + 8))
            if idx == 10 and os.environ.get("MOTH_COUNT_INSTRUCTIONS"):
                measure('resident service', service)
                call('ui_mod_enter', ctx)
                measure('MOD LED empty', lambda: call('ui_mod_leds', ctx, left))
                for slot in range(16):
                    arm.mem_write(0x2003ffc0, word(35))
                    dest = call('mod_dest_id', idx, slot // 8)
                    assert call('mod_pin_set', 0, slot, slot % 8, dest) == 0
                measure('MOD LED full', lambda: call('ui_mod_leds', ctx, left))
                ma = syms['g_mod_audio']
                call('mod_audio_init', ma, engine, 0)
                call('mod_audio_prep_enable', ma, 1)
                measure('MOD prepare x4', lambda: call('mod_audio_prep_run', ma, 4))
                measure('MOD apply', lambda: call('mod_audio_block', ma, 32))
                call('mod_audio_prep_enable', ma, 0)
                call('engine_mod_clear', engine, 0)
                for slot in range(16):
                    call('mod_pin_clear', 0, slot)
            # Observe the PSYN host getter during a sustained note. Verify
            # the effective value reaches the plugin and clearing modulation
            # restores the base sound without another note-on.
            if idx == 5:
                seen = []
                def capture(cpu, addr, size, user):
                    if cpu.reg_read(UC_ARM_REG_R0 + 1) == 0:
                        voice = cpu.reg_read(UC_ARM_REG_R0)
                        seen.append(bytes(cpu.mem_read(voice + 8, 4)))
                addr = syms['get'] & ~1
                hook = arm.hook_add(UC_HOOK_CODE, capture, begin=addr, end=addr)
                call('engine_mod_begin', engine, 0)
                for value in (0.25, -0.25):
                    seen.clear()
                    bits = struct.pack('<f', value)
                    arm.reg_write(UC_ARM_REG_S0, int.from_bytes(bits, 'little'))
                    call('engine_param_mod', engine, 0, 0)
                    render()
                    assert bits in seen, seen
                call('engine_mod_clear', engine, 0)
                seen.clear()
                render()
                assert seen and seen[-1] != bits
                arm.hook_del(hook)
            if idx in (8, 9, 10):
                # Real E1 matrix pin to a control stored in the extension.
                pid = {8: 59, 9: 57, 10: 83}[idx]
                dest = 78 + pid - 37
                ma = syms['g_mod_audio']
                call('mod_audio_init', ma, engine, 0)
                arm.mem_write(0x2003ffc0, word(50))  # fifth argument: depth
                assert call('mod_pin_set', 0, 0, 4, dest) == 0
                assert call('mod_pin_active', 0, idx, 0)
                assert not call('mod_pin_active', 0, 5, 0)
                seen = []
                def capture_extra(cpu, addr, size, user):
                    if cpu.reg_read(UC_ARM_REG_R0 + 1) == pid:
                        voice = cpu.reg_read(UC_ARM_REG_R0)
                        seen.append(struct.unpack('<f', cpu.mem_read(voice + 8 + pid*4, 4))[0])
                addr = syms['get'] & ~1
                hook = arm.hook_add(UC_HOOK_CODE, capture_extra, begin=addr, end=addr)
                call('mod_note_on', 0)
                for _ in range(8):
                    call('mod_audio_block', ma, 32)
                render()
                assert seen, (idx, pid)
                call('mod_pin_clear', 0, 0)
                for _ in range(64):
                    call('mod_audio_block', ma, 32)
                render()
                assert seen[0] > seen[-1], (idx, seen)
                arm.hook_del(hook)
        # Keep the original six factory engines live at once. Return to ACD on a
        # second track and verify its image is shared and reusable.
        call('engine_set_type', engine, 0, 10)
        render()
        service()
        chosen.update(range(7))
        for track in range(1, 7):
            call('engine_set_type', engine, track, 4 + min(track, 5))
        assert service() == sum(1 << i for i in range(5, 11))
        before = len(reads)
        call('engine_set_type', engine, 0, 5)
        render()
        service()
        assert len(reads) == before
        for key in (60, 65, 69, 72):
            arm.reg_write(UC_ARM_REG_S0, 0x3f800000)
            assert call('engine_note_on', engine, 0, key) != 0xffffffff
        assert render() > 0
        for key in (60, 65, 69, 72):
            call('engine_note_off', engine, 0, key)
        call('engine_set_type', engine, 0, 2)
        render()
        chosen.clear()
        assert service() == 0
        chosen.add(0)
        call('engine_set_type', engine, 0, 5)
        assert service() == 32 and note() != 0xffffffff and render() > 0
    chosen.clear()
    chosen.add(0)
    call('engine_set_type', engine, 0, 13)
    render()
    before = len(reads)
    controls(13)
    # Set the same initial values that the SOUND engine picker sends.
    for pid, v in enumerate((1., 3.)):
        arm.reg_write(UC_ARM_REG_S0, struct.unpack('<I', struct.pack('<f', v))[0])
        call('ui_sound_param_changed', ctx, pid)
    arm.mem_write(ctx + 44, word(1))
    assert call('ui_sound_knob', ctx, 1, 6, 0)
    assert call('ui_sound_knob', ctx, 2, 0xffffffff, 0)
    buf = syms['g_project']
    used = call('project_file_save', engine, project, buf, 0xc0000)
    assert 0 < used < 0xc0000
    call('proj_init', project)
    assert 0 < call('project_file_load', engine, project, buf, used) < 0x80000000
    assert call('ui_sound_engine_type_of', ctx) == 13
    for pid, expected in enumerate((7., 2.)):
        call('ui_sound_value', ctx, pid)
        assert arm.reg_read(UC_ARM_REG_S0) == struct.unpack('<I', struct.pack('<f', expected))[0]
    assert service() & (1 << 13) == 0 and note() == 0xffffffff
    assert len(reads) == before
    if os.environ.get("MOTH_COUNT_INSTRUCTIONS"):
        # Mirror the foreground START sequence with a fresh session. All
        # lanes are empty so each search has to inspect the entire pattern.
        la, session = syms["g_la"], syms["g_ses"]
        call("proj_init", project)
        call("seq_config_defaults", cfg)
        assert call("seq_la_init", la, cfg) == 0
        sp = call("step_play_global")
        call("step_play_init", sp)
        call("ses_init", session)
        call("ses_attach_project", session, project)
        call("seq_start", la)  # seq is the first member of seq_la_t
        call("ses_transport_start", session, 0)
        measure("start 16 tracks", lambda: call("step_play_start", sp, la, project, 0))
        measure("rescan track 16", lambda: call("step_play_scan_track", sp, project, 15))
        arm.mem_write(0x2003ffc0, word(1))
        measure("steady lane block", lambda: call("step_play_run", sp, la, project, 1))
    # Exercise SYSTEM on the board binary, mocking save status, the SD marker and reset.
    restarts, messages = [], []
    def clock_hook(cpu, addr, size, user):
        if addr == syms['clock_trial_restart'] & ~1:
            restarts.append(addr)
        elif addr == syms['ui_snprintf'] & ~1:
            messages.append(cpu.reg_read(UC_ARM_REG_R0))
            return
        elif addr == syms['save_active'] & ~1:
            cpu.reg_write(UC_ARM_REG_R0, saving)
        else:
            if addr == syms['clock_trial_enabled'] & ~1:
                cpu.reg_write(UC_ARM_REG_R0, marker & 0xffffffff)
            else:
                assert cpu.reg_read(UC_ARM_REG_R0) == 1 - marker
                cpu.reg_write(UC_ARM_REG_R0, 0)
        cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

    for symbol in ('clock_trial_restart', 'clock_trial_enabled', 'clock_trial_set', 'save_active', 'ui_snprintf'):
        addr = syms[symbol] & ~1
        arm.hook_add(UC_HOOK_CODE, clock_hook, begin=addr, end=addr)

    def push(btn=2):
        call('ui_system_button', ctx, btn, 1)
        call('ui_system_button', ctx, btn, 0)

    for playing, dirty, saving, marker, expected in [
        (0, 0, 0, 0, 'cancel'),
        (1, 0, 0, 0, 'STOP PLAYBACK'),
        (0, 1, 1, 0, 'SAVE IN PROGRESS'),
        (0, 1, 0, 0, 'SAVE PROJECT FIRST'),
        (0, 0, 0, 0, 'restart'),
        (0, 0, 0, 1, 'restart'),
    ]:
        restarts.clear()
        arm.mem_write(syms['g_playing'], word(playing))
        arm.mem_write(syms['g_proj_dirty'], bytes([dirty]))
        call('ui_system_enter', ctx)
        for _ in range(4):
            push(1)  # B down to FW UPD
        arm.mem_write(ctx + 24, word(1))  # Shift
        push()
        push()  # holding Shift cannot confirm
        assert not restarts
        arm.mem_write(ctx + 24, word(0))
        messages.clear()
        push(4 if expected == 'cancel' else 2)
        assert len(restarts) == int(expected == 'restart')
        if expected not in ('cancel', 'restart'):
            actual = bytes(arm.mem_read(messages[-1], 48)).split(b'\0')[0].decode()
            assert actual == expected, (actual, expected)
    print(folder.name, 'passed', len(reads), 'reads', 'PCM', pcm.hexdigest())


if __name__ == '__main__':
    for board in ('rt_bundle', 'plus'):
        run(Path('apps/composer/build/lp_m7_' + board))
        if 'PSYN_DIR' in os.environ:
            folder = Path('apps/composer/build/lp_m7_' + board)
            for idx in plugin_ids():
                run(folder, (idx, None))
            for idx in [*range(5, 11), 14]:
                quiet = run(folder, (idx, 12))
                loud = run(folder, (idx, 127))
                assert 0 < quiet < loud / 4, (board, idx, quiet, loud)
                print(board, idx, 'STEP velocity and eight distinct PCM attacks passed')
