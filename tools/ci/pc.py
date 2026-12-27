"""CI: lists every file on C: and every registry key, and says what changed between two lists.
  pc.py take <list>
  pc.py compare <before> <after> <idle-a> <idle-b> <allowed.txt> <title>
Between idle-a and idle-b only a blank do-nothing installer ran: what moved between them is Windows itself."""
import concurrent.futures as cf, hashlib, os, pickle, re, subprocess, sys, tempfile, time

REG = [r'HKLM\SOFTWARE', r'HKLM\SYSTEM', 'HKCU', r'HKU\.DEFAULT']

def walk(top):
    out, stack = {}, [top]
    while stack:
        d = stack.pop()
        try:
            with os.scandir(d) as it:
                for e in it:
                    try:
                        s = e.stat(follow_symlinks=False)
                        isdir = e.is_dir(follow_symlinks=False)
                        out[e.path] = 'folder' if isdir else (s.st_size, s.st_mtime_ns)
                        if isdir and not s.st_file_attributes & 0x400: stack.append(e.path)
                    except OSError: out[e.path] = 'locked'
        except OSError: pass
    return out

US = 'snake charmer'
US_HEX = ',00,'.join(f'{ord(c):02x}' for c in 'Snake Charmer')      # the same name inside binary values
def names_us(text):
    t = text.lower()
    return US in t or US_HEX in re.sub(r'\\\s+', '', t)

def registry(root):
    f = os.path.join(tempfile.gettempdir(), 'pc-' + re.sub(r'\W', '_', root) + '.reg')
    for _ in range(15):      # it gives up when Windows removes a key while it reads
        if subprocess.run(['reg', 'export', root, f, '/y'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0 and os.path.exists(f): break
        time.sleep(3)
    out = {}
    with open(f, encoding='utf-16', errors='replace') as h: text = h.read()
    os.remove(f)
    for part in text.split('\n\n'):
        part = part.strip()
        if part.startswith('['):
            key, _, body = part.partition(']\n')
            out[key.strip('[]')] = (hashlib.md5(body.encode('utf-8', 'replace')).digest(), names_us(part))
    return out

def take(path):
    t = time.time(); tops, files = [], {}
    for a in os.scandir('C:\\'):
        if a.is_dir(follow_symlinks=False) and not a.stat(follow_symlinks=False).st_file_attributes & 0x400:
            files[a.path] = 'folder'
            try:
                for b in os.scandir(a.path):
                    if b.is_dir(follow_symlinks=False) and not b.stat(follow_symlinks=False).st_file_attributes & 0x400: files[b.path] = 'folder'; tops.append(b.path)
                    elif b.is_file(follow_symlinks=False): s = b.stat(); files[b.path] = (s.st_size, s.st_mtime_ns)
            except OSError: pass
        elif a.is_file(follow_symlinks=False): s = a.stat(); files[a.path] = (s.st_size, s.st_mtime_ns)
    keys = {}
    with cf.ProcessPoolExecutor(4) as p:
        r = [p.submit(registry, x) for x in REG]; w = [p.submit(walk, x) for x in tops]
        for x in w: files.update(x.result())
        for x in r: keys.update(x.result())
    with open(path, 'wb') as h: pickle.dump((files, keys), h, 4)
    print(f'  listed {len(files)} files and folders and {len(keys)} registry keys in {time.time() - t:.0f} s')
    return 0 if len(files) > 50000 and len(keys) > 50000 else 1

def diff(a, b): return {k: ('new' if k not in a else 'gone' if k not in b else 'changed') for k in a.keys() | b.keys() if a.get(k) != b.get(k)}

# Windows' own diary: it writes here whenever any program runs or time passes. Not one of these can hold a plugin, program, song or setting of his.
DIARY = [r'C:\\WindowsAzure\\(Logs|Events)\\',      # the rented robot PC's own cloud agent; a home PC has none
         r'HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AppReadiness\\',      # Windows ticking off its own first sign-in jobs, at a different moment in every run
         r'C:\\Windows\\(Prefetch|Logs|Temp|ServiceState|SoftwareDistribution|AppCompat|appcompat|ServiceProfiles|SystemTemp|Panther|debug|INF)\b', r'C:\\Windows\\System32\\(config|winevt|sru|LogFiles|wbem|WDI|catroot2|Tasks|SleepStudy)\b',
         r'C:\\ProgramData\\Microsoft\\(Windows Defender|Windows\\(WER|AppRepository|Caches|wfp)|Diagnosis|Search|Network|EdgeUpdate|Crypto)\b', r'C:\\ProgramData\\(Packages|USOShared|USOPrivate|regid|GitHub|docker)\b', r'C:\\Windows\\WindowsUpdate\.log',
         r'C:\\Users\\[^\\]+\\(NTUSER|ntuser)', r'C:\\Users\\[^\\]+\\AppData\\Local\\(Temp|D3DSCache|ConnectedDevicesPlatform|CrashDumps|Packages|Microsoft\\(Windows|CLR_v4\.0|PowerShell|Windows Shell|Edge|Internet Explorer|TokenBroker))\b',
         r'C:\\Users\\[^\\]+\\AppData\\(Local\\Microsoft|Roaming\\Microsoft\\Windows\\(Recent|PowerShell)|LocalLow\\Microsoft\\CryptnetUrlCache)\b', r'C:\\Windows\\(System32\\config\\systemprofile|assembly|Microsoft\.NET)\b', r'C:\\(pagefile|swapfile|hiberfil)\.sys',
         r'HKEY_LOCAL_MACHINE\\SYSTEM\\[^\\]+\\(Services\\(bam|Tcpip|W32Time|SharedAccess|BITS|WdFilter|WdNisDrv|rdyboost|Dnscache|dam|LanmanServer|NetBT|iphlpsvc)|Control\\(Session Manager\\AppCompatCache|WMI|DeviceClasses|Lsa|hivelist|Power|Nsi|Winlogon|Diagnostics))\b',
         r'HKEY_LOCAL_MACHINE\\SOFTWARE\\(Microsoft\\(Windows NT\\CurrentVersion\\(Schedule|Notifications|AppCompatFlags|SPP|Perflib|SoftwareProtectionPlatform|Prefetcher|ProfileList|DiagTrack|Diagnostics)|Windows\\CurrentVersion\\(AppModel|WINEVT|Diagnostics|Appx|DeliveryOptimization|SideBySide|Authentication|CloudExperienceHost|SystemProtectedUserData|WindowsUpdate|Installer|Explorer\\Volatile)|WindowsUpdate|Windows Defender|DataCollection|RADAR|Tracing|SQMClient|Provisioning|SecurityManager|Multimedia\\Audio|Windows Search|Dfrg|EventSystem|Wbem)|WOW6432Node\\Microsoft\\(EdgeUpdate|Windows NT))\b',
         r'HKEY_(CURRENT_USER|USERS\\\.DEFAULT)\\(Software\\(Microsoft\\(Windows\\(CurrentVersion\\(Explorer|Search|CloudStore|ContentDeliveryManager|Internet Settings|PushNotifications|ActivityDataModel|Diagnostics)|Shell|Windows Error Reporting)|Windows NT\\CurrentVersion\\(AppCompatFlags|HostActivityManager)|Input|Multimedia|Direct3D|SystemCertificates|RestartManager)|Classes\\Local Settings)|Volatile Environment)\b',
         r'HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\UFH\\SHC$']      # Explorer's list of Start menu shortcuts it has seen
diary = [re.compile(x, re.I) for x in DIARY]
parent = lambda k: k.rpartition('\\')[0]

def compare(before, after, ia, ib, allowed, title):
    load = lambda p: pickle.load(open(p, 'rb'))
    A, B, I, J = load(before), load(after), load(ia), load(ib)
    allow = [l.strip().lower() for l in open(allowed, encoding='utf-8-sig') if l.strip()]
    idle = {**diff(I[0], J[0]), **diff(I[1], J[1])}
    changed = {**diff(A[0], B[0]), **diff(A[1], B[1])}
    # a folder's own time stamp is not recorded, so a folder shows up only when it is new or gone
    mine = lambda k: any(k.lower() == a or k.lower().startswith(a + '\\') for a in allow)
    ours, windows, other = [], [], []
    for k, what in sorted(changed.items()):
        if mine(k): ours.append((what, k))
        elif k in idle or any(d.match(k) for d in diary): windows.append((what, k))
        else: other.append((what, k))
    print(f'  {title}: {len(ours)} of ours, {len(windows)} in Windows\' own logs and caches, {len(other)} anywhere else')
    for what, k in ours[:45]: print(f'      ours: {what}  {k}')
    groups = {}
    for _, k in windows: g = '\\'.join(k.split('\\')[:6]); groups[g] = groups.get(g, 0) + 1
    print("      Windows' own: " + '; '.join(f'{g} ({n})' for g, n in sorted(groups.items(), key=lambda x: -x[1])[:30]))
    for what, k in windows:      # what Windows itself noted down about us
        v = B[1].get(k)
        if (v and v[1] and not (A[1].get(k) or (0, 0))[1]) or 'snake' in k.lower(): print(f'      Windows noted us in: {k}')
    for what, k in other[:60]: print(f'      ELSEWHERE: {what}  {k}')
    print(('  PASS  ' if not other else '  FAIL  ') + title + ': nothing else on the PC changed')
    return 1 if other else 0

if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.exit(take(sys.argv[2]) if sys.argv[1] == 'take' else compare(*sys.argv[2:]))
