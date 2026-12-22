"""Read-only: print the live camera-related settings of a running HL2 Anniversary or Black Mesa.
usage: snapshot.py <pid> hl2|bm

Names are read from the game's own ConVar objects, so a wrong address shows up as a wrong name.
HL2 (hl2_complete client.dll): code reads ConVar floats unobfuscated through pointer globals.
Black Mesa (bms client.dll): ConVar values are XORed with the parent ConVar's address.
"""
import ctypes, ctypes.wintypes as w, struct, sys

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)
pid, game = int(sys.argv[1]), sys.argv[2]
h = k32.OpenProcess(0x0400 | 0x0010, False, pid)
if not h:
    sys.exit(f'OpenProcess failed {ctypes.get_last_error()}')


def module(suffix):
    mods = (ctypes.c_void_p * 4096)(); n = w.DWORD()
    psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(n), 3)
    for m in mods[: n.value // ctypes.sizeof(ctypes.c_void_p)]:
        if not m:
            continue
        b = ctypes.create_unicode_buffer(260)
        psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), b, 260)
        if b.value.lower().endswith(suffix):
            return m
    sys.exit(f'{suffix} not loaded')


def rd(a, n=4):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    if not k32.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(g)):
        return b'\0' * n
    return b.raw


u32 = lambda a: struct.unpack('<I', rd(a))[0]
f32 = lambda a: struct.unpack('<f', rd(a))[0]
cstr = lambda a: rd(a, 64).split(b'\0')[0].decode(errors='replace')


def show_cvar(parent, xor):
    name = cstr(u32(parent + 0x0c))
    fb, ib = u32(parent + 0x2c), u32(parent + 0x30)
    if xor:
        fb ^= parent; ib ^= parent
    f = struct.unpack('<f', struct.pack('<I', fb))[0]
    i = struct.unpack('<i', struct.pack('<I', ib))[0]
    print(f'  {name:36s} {f:10.4f}   (int {i})')


if game == 'hl2':
    cl = module(r'hl2_complete\bin\client.dll')
    # Pointer globals read by the camera code (client RVAs), see research/findings.md
    for rva in (0x4d257c, 0x4d218c, 0x4d221c, 0x4d2414,   # mouse, yaw, pitch, sensitivity scale
                0x4cc074, 0x4d22ac, 0x4d2384,             # slowdown gate cvars
                0x4e5734, 0x4e577c):
        show_cvar(u32(cl + rva), False)
    print(f'  {"gHUD FOV sensitivity factor (+0xc)":36s} {f32(cl + 0x4cdd04):10.4f}')
    gp = u32(cl + 0x478228)
elif game == 'bm':
    cl = module(r'bms\bin\client.dll')
    for rva in (0x5e0c90, 0x5e0d08,                      # in_gyro_look yaw/pitch (Camera action)
                0x5e0c18, 0x5e0ba0,                      # in_joy_look pitch/yaw (Joystick Camera)
                0x5df250, 0x5df1d8):                     # cl_pitchspeed, cl_yawspeed
        obj = cl + rva
        show_cvar(u32(obj + 0x1c), True)
    gp = u32(cl + 0x553a00)
else:
    sys.exit('game must be hl2 or bm')

print(f'  {"gpGlobals interval_per_tick":36s} {f32(gp + 0x1c):10.6f}   ({1 / f32(gp + 0x1c):.2f} Hz)')
print(f'  {"gpGlobals frametime":36s} {f32(gp + 0x10):10.6f}   (framecount {u32(gp + 4)})')
