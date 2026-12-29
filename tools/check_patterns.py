"""Offline check of the plugin's search steps against client.dll, and server.dll next to it (mirrors src/).
usage: python check_patterns.py "<Black Mesa>/bms/bin/client.dll"
"""
import os, re, struct, sys

data = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', data, 0x3c)[0]
nsec = struct.unpack_from('<H', data, pe + 6)[0]
optsz = struct.unpack_from('<H', data, pe + 20)[0]
base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
secs = {}
for i in range(nsec):
    o = pe + 24 + optsz + i * 40
    name = data[o:o + 8].rstrip(b'\0').decode()
    vsz, va, rsz, raw = struct.unpack_from('<IIII', data, o + 8)
    secs[name] = (va, vsz, raw, rsz)

def sec_bytes(name):
    va, vsz, raw, rsz = secs[name]
    return data[raw:raw + min(vsz, rsz)], base + va

text, text_va = sec_bytes('.text')
rdata, rdata_va = sec_bytes('.rdata')
ok = True

s = b'Gyro input: %f, %f\0'
hits = [m.start() for m in re.finditer(re.escape(s), rdata)]
print('1. anchor string matches:', len(hits)); ok &= len(hits) == 1
str_va = rdata_va + hits[0]
push = b'\x68' + struct.pack('<I', str_va)
pushes = [m.start() for m in re.finditer(re.escape(push), text)]
print('   pushes of it:', len(pushes), [hex(text_va + p) for p in pushes]); ok &= len(pushes) == 1

p = pushes[0]; fn = None
while p > 3 and p > pushes[0] - 0x400:
    if text[p:p + 3] == b'\x55\x8b\xec' and (text[p - 1] in (0xCC, 0xC3) or text[p - 3] == 0xC2):
        fn = p; break
    p -= 1
print('   function start:', hex(text_va + fn) if fn is not None else None); ok &= fn is not None

m = re.search(rb'\x8b\x0d(....)\x8b\x15....\xf3\x0f\x59\x41\x1c', text[fn:fn + 0x200], re.S)
print('2. gpGlobals pointer:', hex(struct.unpack('<I', m.group(1))[0]) if m else None); ok &= m is not None

target = text_va + fn
calls = []
for m in re.finditer(rb'\xe8', text):
    i = m.start()
    if i + 5 <= len(text) and text_va + i + 5 + struct.unpack_from('<i', text, i + 1)[0] == target:
        calls.append(text_va + i)
print('3. calls to it:', len(calls), [hex(c) for c in calls]); ok &= len(calls) == 1

# --- v0.2: Black Mesa's view pull (mirrors MagnetismRemoveInstall in src/aim_assist.cpp)
def str_va(s):
    h = [m.start() for m in re.finditer(re.escape(s.encode() + b'\0'), rdata)]
    return rdata_va + h[0] if h else None

def pushes_of(va):
    return [m.start() for m in re.finditer(re.escape(b'\x68' + struct.pack('<I', va)), text)]

def func_start(p):
    q = p
    while q > 3 and q > p - 0x400:
        if text[q:q + 3] == b'\x55\x8b\xec' and (text[q - 1] in (0xCC, 0xC3) or text[q - 3] == 0xC2):
            return q
        q -= 1
    return None

def pushes_in(fn, s):
    va = str_va(s)
    return va is not None and (b'\x68' + struct.pack('<I', va)) in text[fn:fn + 0x100]

m1 = str_va('sk_autoaim_magnetism1')
print('4. magnetism cvar string:', hex(m1) if m1 else None); ok &= m1 is not None
cands = set()
for p in pushes_of(m1) if m1 else []:
    fn2 = func_start(p)
    if fn2 is not None and pushes_in(fn2, 'sk_autoaim_magnetism2') and pushes_in(fn2, 'sk_autoaim_magnetism3'):
        cands.add(fn2)
print('   functions using all three skill cvars:', [hex(text_va + c) for c in cands]); ok &= len(cands) == 1
if len(cands) == 1:
    target = text_va + cands.pop()
    mcalls = []
    for m in re.finditer(rb'\xe8', text):
        i = m.start()
        if i + 5 <= len(text) and text_va + i + 5 + struct.unpack_from('<i', text, i + 1)[0] == target:
            mcalls.append(text_va + i)
    print('5. calls to it:', len(mcalls), [hex(c) for c in mcalls]); ok &= len(mcalls) == 1

# --- v0.2: interfaces and network names the slowdown looks up at run time
for s in ('VClientEntityList003', 'm_fOnTarget', 'm_hAutoAimTarget', 'm_vecAutoAimPoint', 'm_vecOrigin',
          'm_vecViewOffset[0]', 'm_hActiveWeapon', 'CWeapon_357', 'CBlackMesaPlayer',
          'm_vecVelocity[0]', 'm_hVehicle'):
    found = str_va(s) is not None
    print('6. string %-22s %s' % (s, 'present' if found else 'MISSING')); ok &= found
# --- v0.4: server.dll, the guns' firing function and the auto-aim function (mirrors src/bullet_bend.cpp)
srv = open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), 'server.dll'), 'rb').read()
pe = struct.unpack_from('<I', srv, 0x3c)[0]
sbase = struct.unpack_from('<I', srv, pe + 24 + 28)[0]
ssecs = []
for i in range(struct.unpack_from('<H', srv, pe + 6)[0]):
    o = pe + 24 + struct.unpack_from('<H', srv, pe + 20)[0] + i * 40
    ssecs.append((srv[o:o + 8].rstrip(b'\0'),) + struct.unpack_from('<IIII', srv, o + 8))
_, vsz, va, rsz, raw = next(x for x in ssecs if x[0] == b'.text')
stext, stext_va = srv[raw:raw + min(vsz, rsz)], sbase + va

def file_to_va(p):
    return next((sbase + v + p - r for _, _, v, rs, r in ssecs if r <= p < r + rs), None)

def va_to_file(a):
    return next((a - sbase - v + r for _, vs, v, rs, r in ssecs if v <= a - sbase < v + min(vs, rs)), None)

def from_source(name, file='bullet_bend.cpp'):
    src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', file)).read()
    body = re.search(name + r' = \{(.*?)\};', src, re.S).group(1)
    vals = [int(t, 16) for t in re.findall(r'0x[0-9A-Fa-f]+', re.sub(r'//.*', '', body))]
    return b''.join(b'.' if t == 0x100 else re.escape(bytes([t])) for t in vals)

found = {}
for name, what in (('kFirePattern', 'firing function'), ('kAutoaimPattern', 'auto-aim function')):
    hits = [stext_va + m.start() for m in re.finditer(from_source(name), stext, re.S)]
    print('7. server %s:' % what, [hex(h) for h in hits]); ok &= len(hits) == 1
    found[name] = hits[0] if hits else None
fcalls = [stext_va + m.start() for m in re.finditer(rb'\xe8', stext) if m.start() + 5 <= len(stext)
          and stext_va + m.start() + 5 + struct.unpack_from('<i', stext, m.start() + 1)[0] == found['kFirePattern']]
print('8. gun calls to it (5 expected):', len(fcalls), [hex(c) for c in fcalls]); ok &= len(fcalls) == 5

# The player class: type descriptor -> complete object locator -> vtable; the auto-aim function must be the player's own.
td = file_to_va(srv.find(b'.?AVCBlackMesaPlayer@@\0') - 8)
tables = []
for m in re.finditer(re.escape(struct.pack('<I', td)), srv):
    loc = m.start() - 12
    if loc % 4 == 0 and srv[loc:loc + 8] == b'\0' * 8 and file_to_va(loc):
        for n in re.finditer(re.escape(struct.pack('<I', file_to_va(loc))), srv):
            tables.append(n.start() + 4)
slots = []
for t in tables:
    for i in range(0x800 // 4):
        f, = struct.unpack_from('<I', srv, t + 4 * i)
        if not stext_va <= f < stext_va + len(stext): break
        if f == found['kAutoaimPattern']: slots.append(hex(4 * i))
print('9. player class found:', len(tables), 'vtable; auto-aim function at slot', slots)
ok &= len(tables) == 1 and len(slots) == 1

# --- v0.5: the aim-assist angle limit (mirrors src/aim_limit.cpp)
limits = [file_to_va(m.start()) for m in re.finditer(re.escape(struct.pack('<f', 0.9921875)), srv)]
limits = [struct.pack('<I', a) for a in limits if a]
for what, head, tail in (('weapon', b'\xcc\xd9\x05', b'\xc3\xcc'),
                         ('target search', b'\xf3\x0f\x10\x05', b'\x0f\x2f\x45\xa0\x76')):
    hits = [hex(stext_va + m.start()) for a in limits for m in re.finditer(re.escape(head + a + tail), stext)]
    print('10. angle limit in the %s:' % what, hits); ok &= len(hits) == 1

# --- v0.6: the engine's ServerCommand, slot 36 of IVEngineServer (mirrors src/user_config.cpp)
eng = open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), '..', '..', 'bin', 'engine.dll'), 'rb').read()
pe = struct.unpack_from('<I', eng, 0x3c)[0]
ebase = struct.unpack_from('<I', eng, pe + 52)[0]
esecs = [struct.unpack_from('<IIII', eng, pe + 24 + struct.unpack_from('<H', eng, pe + 20)[0] + i * 40 + 8)
         for i in range(struct.unpack_from('<H', eng, pe + 6)[0])]
eva = lambda p: next((ebase + v + p - r for _, v, rs, r in esecs if r <= p < r + rs), None)
efile = lambda a: next((a - ebase - v + r for _, v, rs, r in esecs if v <= a - ebase < v + rs), None)
found36 = []
for name in (b'.?AVCVEngineServer@@\0', b'.?AVCVEngineServer22@@\0'):
    td = eva(eng.find(name) - 8)
    for m in re.finditer(re.escape(struct.pack('<I', td)), eng):
        loc = m.start() - 12
        if loc % 4 or eng[loc:loc + 8] != b'\0' * 8 or not eva(loc): continue
        for q in re.finditer(re.escape(struct.pack('<I', eva(loc))), eng):
            f = efile(struct.unpack_from('<I', eng, q.start() + 4 + 36 * 4)[0])
            found36.append(f is not None and eng[f:f + 10] == bytes.fromhex('558bec568b750885f675'))
print('11. engine command function in slot 36:', found36); ok &= len(found36) == 2 and all(found36)

# --- v0.6 alpha 2: the networked FOV fields the zoom rule reads (mirrors src/aim_assist.cpp)
cli = open(sys.argv[1], 'rb').read()
names = ('m_iFOV', 'm_iFOVStart', 'm_flFOVTime', 'm_flFOVRate', 'm_iDefaultFOV')
counts = [len(re.findall(b'\0' + n.encode() + b'\0', cli)) for n in names]
print('12. FOV field names in client.dll:', dict(zip(names, counts))); ok &= all(counts)

# --- v0.6 alpha 2: the optional reticle (mirrors src/reticle.cpp). Each drawing function is looked up in its class's
# vtable and must match, and must take as many arguments as the plugin passes.
class Image:
    def __init__(self, path):
        d = self.d = open(path, 'rb').read()
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        self.base = struct.unpack_from('<I', d, pe + 52)[0]
        at = pe + 24 + struct.unpack_from('<H', d, pe + 20)[0]
        self.secs = [struct.unpack_from('<IIII', d, at + i * 40 + 8) for i in range(struct.unpack_from('<H', d, pe + 6)[0])]
    def va(self, p): return next((self.base + v + p - r for _, v, rs, r in self.secs if r <= p < r + rs), None)
    def at(self, a): return next((a - self.base - v + r for _, v, rs, r in self.secs if v <= a - self.base < v + rs), None)
    def vtables(self, cls):  # file offsets of the class's main vtable
        name = self.d.find(b'.?AV' + cls + b'@@\0')
        if name < 0: return []
        out = []
        for m in re.finditer(re.escape(struct.pack('<I', self.va(name - 8))), self.d):
            loc = m.start() - 12
            if loc % 4 or self.d[loc:loc + 8] != b'\0' * 8 or not self.va(loc): continue
            out += [q.start() + 4 for q in re.finditer(re.escape(struct.pack('<I', self.va(loc))), self.d)]
        return out
    def method(self, vt, slot): return self.at(struct.unpack_from('<I', self.d, vt + slot * 4)[0])

rsrc = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'reticle.cpp')).read()
rsrc_slot = lambda n, src=rsrc: eval(re.search(n + r' = (0x[0-9A-Fa-f]+ / 4|\d+);', src).group(1).replace('/', '//'))
hits = re.findall(from_source('kDrawPattern', 'reticle.cpp'), text, re.S)
print('13. crosshair function:', len(hits)); ok &= len(hits) == 1

bin_dir = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), '..', '..', 'bin')
surf, mats, cimg = Image(os.path.join(bin_dir, 'vguimatsurface.dll')), Image(os.path.join(bin_dir, 'materialsystem.dll')), Image(sys.argv[1])
want = [(surf, b'CMatSystemSurface', n) for n in ('SetColor', 'SetTextureData', 'SetTexture', 'NewTexture', 'ScreenSize', 'DrawPart', 'GetMaterial')]
want += [(mats, b'CMaterial_QueueFriendly', 'SetFlag')]
want += [(cimg, b'C_Weapon_' + w, n) for w in (b'Glock', b'357', b'MP5', b'Shotgun', b'Crossbow', b'RPG', b'Tau', b'Gluon', b'HiveHand', b'Crowbar')
         for n in ('MaxClip', 'Clip')]
psrc = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'player_state.cpp')).read()
bad = []
for img, cls, n in want:
    src, name = (psrc, 'player_state.cpp') if 'Clip' in n else (rsrc, 'reticle.cpp')
    vts = img.vtables(cls)
    f = img.method(vts[0], rsrc_slot('k%sSlot' % n, src)) if len(vts) == 1 else None
    if f is None or not re.match(from_source('k%sPattern' % n, name), img.d[f:f + 64], re.S): bad.append((cls.decode(), n))
print('14. drawing and ammo functions: %d checked, not matching:' % len(want), bad); ok &= not bad
# The bytes each function removes from the stack, 4 per argument. The pass-through ones end in a jump, so follow it into the
# texture dictionary's vtable.
vt, dic = surf.vtables(b'CMatSystemSurface')[0], surf.vtables(b'CTextureDictionary')[0]
def pops(f):
    m = re.search(rb'\x5d\xc2(..)', surf.d[f:f + 0x200], re.S)
    return struct.unpack('<H', m.group(1))[0]
args = {n: pops(surf.method(vt, rsrc_slot('k%sSlot' % n))) // 4 for n in ('SetColor', 'SetTexture', 'ScreenSize', 'DrawPart')}
args.update({n: pops(surf.method(dic, s)) // 4 for n, s in (('SetTextureData', 18), ('NewTexture', 0), ('GetMaterial', 11))})
print('15. arguments each takes:', args)
ok &= args == {'SetColor': 4, 'SetTexture': 1, 'ScreenSize': 2, 'DrawPart': 8, 'SetTextureData': 6, 'NewTexture': 2, 'GetMaterial': 1}

# The player limit the mod reads to stay out of multiplayer: Black Mesa's client compares the same value with 1 itself.
glob = re.search(rb'\x8b\x0d(....)\x8b\x15....\xf3\x0f\x59\x41\x1c', cimg.d, re.S).group(1)
n = len(re.findall(rb'(?:\xa1|\x8b[\x05\x0d\x15\x1d\x25\x2d\x35\x3d])' + re.escape(glob) + rb'.{0,12}?\x83[\x78-\x7f]\x14\x01', cimg.d, re.S))
print('16. places where Black Mesa compares the player limit with 1:', n); ok &= n >= 10

# The low ammo beep (src/beeps.cpp): Black Mesa ships the sound, and the engine's playvol command is there with no cheat or other flag.
bms_dir = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), '..')
tree = open(os.path.join(bms_dir, 'bms_sound_vo_english_dir.vpk'), 'rb').read()
at = tree.find(b'\0sound/hev_vox\0')
sound = at >= 0 and b'ammowarning\0' in tree[at:]
help_text = eva(eng.find(b'Play a sound at a specified volume.\0'))
playvol = re.findall(rb'\x6a\x00\x6a(.)\x68' + re.escape(struct.pack('<I', help_text)) + rb'\x68....\x68(....)', eng, re.S)
flags = [f[0] for f, name in playvol if eng[efile(struct.unpack('<I', name)[0]):].startswith(b'playvol\0')]
print('17. warning sound shipped:', sound, ' playvol command flags:', flags); ok &= sound and flags == [0]

# The target sizes (mirrors src/target_size.cpp): one default size function with 48 and 24, once in the player's method table, and
# the server tools' entity lookup in slot 1.
simg = Image(os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), 'server.dll'))
number = lambda a: struct.unpack_from('<f', simg.d, simg.at(struct.unpack('<I', a)[0]))[0]
sizes = [m.start() for m in re.finditer(from_source('kDefaultSizePattern', 'target_size.cpp'), simg.d, re.S)
         if (number(simg.d[m.start() + 21:m.start() + 25]), number(simg.d[m.start() + 28:m.start() + 32])) == (48.0, 24.0)]
player = simg.vtables(b'CBlackMesaPlayer')[0]
slots = [i for i in range(256) if len(sizes) == 1 and simg.method(player, i) == sizes[0]]
print('18. default size function:', [hex(simg.va(s)) for s in sizes], ' slot in the player:', slots); ok &= len(sizes) == 1 and len(slots) == 1
tools = simg.vtables(b'CServerTools')
lookup = len(tools) == 1 and re.match(from_source('kServerEntityPattern', 'target_size.cpp'), simg.d[simg.method(tools[0], 1):][:32], re.S)
print('19. entity lookup in the server tools:', bool(lookup)); ok &= bool(lookup) and b'\0VSERVERTOOLS003\0' in simg.d

# Near misses at barrels (mirrors src/object_targets.cpp): the search asks everything whether it is alive, and props say no.
alive = [m.start() for m in re.finditer(from_source('kAlivePattern', 'object_targets.cpp'), simg.d, re.S)]
npc = [m.start() for m in re.finditer(from_source('kNpcPattern', 'object_targets.cpp'), simg.d, re.S)]
places = [struct.unpack_from('<I', simg.d, p)[0] // 4 for p in [a + 6 for a in alive] + [n + 7 for n in npc]]
no = [simg.d[simg.method(simg.vtables(b'CPhysicsProp')[0], s):][:3] == b'\x32\xc0\xc3' for s in places]
print('20. alive check in the search:', [hex(simg.va(a)) for a in alive], ' props answer no to alive and to NPC:', no)
ok &= len(alive) == 1 and len(npc) == 1 and no == [True, True]

print('ALL CHECKS PASS' if ok else 'CHECK FAILED')
sys.exit(0 if ok else 1)
