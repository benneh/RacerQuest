"""Verify and preserve the selected APK without installing it."""
import datetime,hashlib,json,re,shutil,subprocess,zipfile
from build import ROOT,SDK,JAVA,BUILD
import argparse
parser=argparse.ArgumentParser()
parser.add_argument('--release',action='store_true')
release=parser.parse_args().release
apk=ROOT/'dist'/('RacerQuest-release.apk' if release else 'RacerQuest-development.apk')
def run(*args):
    p=subprocess.run(list(map(str,args)),capture_output=True,text=True)
    if p.returncode:raise RuntimeError(p.stdout+p.stderr)
    return p.stdout.strip()
signature=run(JAVA/'bin/java.exe','-jar',SDK/'build-tools/36.0.0/lib/apksigner.jar','verify','--verbose',apk)
badging=run(SDK/'build-tools/36.0.0/aapt2.exe','dump','badging',apk)
package=re.search(r"package: name='([^']+)' versionCode='([^']+)' versionName='([^']+)'",badging)
if not package or package[1]!='com.benhacks.racerquest':raise RuntimeError('Unexpected package')
version=package[3]
if not re.search(r"application: label='[^']*' icon='res/",badging) or "banner='res/" not in badging:raise RuntimeError('Missing app icon or banner')
if release:
    if not re.fullmatch(r'\d+\.\d+\.\d+',version) or 'application-debuggable' in badging:
        raise RuntimeError('Invalid release version or debuggable APK')
    if "application-label:'RacerQuest'" not in badging and "application: label='RacerQuest'" not in badging:
        raise RuntimeError('Unexpected release label')
elif not version.endswith('-dev'):
    raise RuntimeError('Expected a development build')
with zipfile.ZipFile(apk) as archive:
    if archive.testzip():raise RuntimeError('APK CRC failure')
    names=archive.namelist()
    allowed={'AndroidManifest.xml','classes.dex','resources.arsc','lib/arm64-v8a/libracerquest.so',
        'lib/arm64-v8a/libopenxr_loader.so'}
    from legal_pages import assets as legal_assets
    legal=legal_assets(ROOT)
    allowed.update(legal)
    if any(n not in names or archive.read(n)!=data for n,data in legal.items()):
        raise RuntimeError('Missing or stale offline notices')
    if {n for n in names if n.startswith('assets/controllers/')} != {'assets/controllers/grip-'+side+ext for side in ('left','right') for ext in ('.rqcm','.rqct')}:
        raise RuntimeError('Unexpected controller asset')
    if any(n not in allowed and not n.startswith(('META-INF/','res/','assets/controllers/')) for n in names):
        raise RuntimeError('Unexpected packaged content')
    required={'classes.dex','lib/arm64-v8a/libracerquest.so','lib/arm64-v8a/libopenxr_loader.so',
        'assets/controllers/grip-left.rqcm','assets/controllers/grip-left.rqct',
        'assets/controllers/grip-right.rqcm','assets/controllers/grip-right.rqct'}
    if not required.issubset(names):
        raise RuntimeError('Missing app binary')
    binary=archive.read('lib/arm64-v8a/libracerquest.so')
    markers=(b'AMediaCodec_createEncoderByType',b'AMediaMuxer_writeSampleData',
             b'CAPTURE_START',b'Menu capture (',b'Race capture 60 fps',b'Capture camera:',b'Capture size:')
    if any((marker in binary)==release for marker in markers):
        raise RuntimeError('Unexpected video capture configuration in packaged native library')
    nativeSha=hashlib.sha256(archive.read('lib/arm64-v8a/libracerquest.so')).hexdigest()
    if nativeSha!=hashlib.sha256((BUILD/'libracerquest.so').read_bytes()).hexdigest():
        raise RuntimeError('Packaged native code differs from current build')
sha=hashlib.sha256(apk.read_bytes()).hexdigest()
saved=ROOT/f'dist/RacerQuest-v{version}{"-code"+package[2] if release else ""}.apk'
if saved.exists() and hashlib.sha256(saved.read_bytes()).hexdigest()!=sha:
    raise RuntimeError('Versioned APK already exists with different content; increment version')
if not saved.exists():shutil.copyfile(apk,saved)
report={'utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),'version':package[3],
    'nativeSha256':nativeSha,
    'versionCode':int(package[2]),'sha256':sha,'bytes':apk.stat().st_size,
    'signature':signature,'entries':names,'artifact':str(saved),'installed':False}
(ROOT/f'build/quest-v{version.replace(".","")}-package.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps({k:report[k] for k in ('version','versionCode','sha256','bytes','artifact')}))
