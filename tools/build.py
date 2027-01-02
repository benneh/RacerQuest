"""Build ARM64 APK using the installed Android toolchain; no Gradle downloads."""
import argparse, os, pathlib, subprocess, zipfile
ROOT = pathlib.Path(__file__).resolve().parents[1]
BASE = pathlib.Path(os.environ.get('RACER_ANDROID_TOOLS', r'C:\Program Files\Unity\Hub\Editor\6000.5.3f1\Editor\Data\PlaybackEngines\AndroidPlayer'))
SDK, NDK, JAVA = BASE/'SDK', BASE/'NDK', BASE/'OpenJDK'
BUILD = ROOT/'build'/'android'
def run(*args):
    subprocess.run([str(x) for x in args], cwd=ROOT, check=True)
def native(all_targets=False, release=False):
    cmake=SDK/'cmake/3.22.1/bin/cmake.exe'
    run(cmake,'-S',ROOT,'-B',BUILD,'-G','Ninja',
        '-DCMAKE_MAKE_PROGRAM='+str(SDK/'cmake/3.22.1/bin/ninja.exe'),
        '-DCMAKE_TOOLCHAIN_FILE='+str(NDK/'build/cmake/android.toolchain.cmake'),
        '-DRQ_VIDEO_CAPTURE='+('OFF' if release else 'ON'),
        '-DANDROID_ABI=arm64-v8a','-DANDROID_PLATFORM=android-29',
        '-DANDROID_STL=c++_static','-DCMAKE_BUILD_TYPE=Release',
        f'-DCMAKE_CXX_FLAGS=--driver-mode=g++ -ffile-prefix-map="{ROOT.as_posix()}"=.',
        f'-DCMAKE_C_FLAGS=-ffile-prefix-map="{ROOT.as_posix()}"=.',
        '-DCMAKE_SHARED_LINKER_FLAGS='+('-Wl,--strip-debug' if release else ''),
        '-DPython3_EXECUTABLE='+str(pathlib.Path(os.sys.executable)))
    targets=[] if all_targets else ['--target','racerquest']
    run(cmake,'--build',BUILD,*targets,'--parallel','8')
def apk(release=False):
    expected = 'RQ_VIDEO_CAPTURE:BOOL=' + ('OFF' if release else 'ON')
    if expected not in (BUILD/'CMakeCache.txt').read_text().splitlines():
        raise RuntimeError('Native capture setting does not match APK type. Rebuild first.')
    manifest=ROOT/'android/AndroidManifest.xml'
    if not release:
        import xml.etree.ElementTree as ET
        ns='{http://schemas.android.com/apk/res/android}'
        ET.register_namespace('android',ns[1:-1])
        tree=ET.parse(manifest)
        tree.getroot().attrib[ns+'versionName']+='-dev'
        tree.find('application').attrib.update({ns+'debuggable':'true',ns+'label':'RacerQuest - Development'})
        manifest=BUILD/'AndroidManifest.xml'
        tree.write(manifest,encoding='utf-8')
    bt=SDK/'build-tools/36.0.0'; jar=SDK/'platforms/android-34/android.jar'
    classes=BUILD/'classes'; classes.mkdir(parents=True,exist_ok=True)
    dex=BUILD/'dex'; dex.mkdir(exist_ok=True)
    sources=sorted((ROOT/'android/src').rglob('*.java'))
    run(JAVA/'bin/javac.exe','-source','8','-target','8','-classpath',jar,'-d',classes,*sources)
    run(JAVA/'bin/java.exe','-cp',bt/'lib/d8.jar','com.android.tools.r8.D8','--lib',jar,'--min-api','29','--output',dex,*sorted(classes.rglob('*.class')))
    unsigned=BUILD/'unsigned.apk'
    resources=BUILD/'resources.zip'
    run(bt/'aapt2.exe','compile','--dir',ROOT/'android/res','-o',resources)
    run(bt/'aapt2.exe','link','-I',jar,'--manifest',manifest,'--min-sdk-version','29','--target-sdk-version','32','-o',unsigned,resources)
    with zipfile.ZipFile(unsigned,'a',compression=zipfile.ZIP_DEFLATED) as z:
        z.write(dex/'classes.dex','classes.dex')
        z.write(BUILD/'libracerquest.so','lib/arm64-v8a/libracerquest.so')
        z.write(BUILD/'third_party/OpenXR-SDK/src/loader/libopenxr_loader.so','lib/arm64-v8a/libopenxr_loader.so')
        from legal_pages import assets as legal_assets
        for name,data in legal_assets(ROOT).items():
            z.writestr(name,data)
        for asset in sorted((ROOT/'assets/grips').iterdir()):
            if asset.name in {'grip-'+side+suffix for side in ('left','right') for suffix in ('.rqcm','.rqct')}:
                z.write(asset,'assets/controllers/'+asset.name)
    local=pathlib.Path(os.environ.get('RACER_KEYS',ROOT/'local')); local.mkdir(exist_ok=True); key=local/('release.keystore' if release else 'development.keystore')
    # Keep the signing identity private and reusable outside the source tree.
    if release:
        if 'RACER_KEYS' in os.environ and not key.is_file(): raise RuntimeError('The release key is missing from RACER_KEYS')
        import secrets
        password=local/'release.password'
        if not key.exists() and not password.exists():
            with password.open('x',encoding='ascii') as handle:
                handle.write(secrets.token_urlsafe(36))
        if not password.is_file(): raise RuntimeError('Restore local/release.password for this release key')
        passargs=['-storepass:file',password,'-keypass:file',password]
        signerpass='file:'+str(password)
        alias='racerquest-release'
    else:
        passargs=['-storepass','android','-keypass','android']
        signerpass='pass:android'
        alias='racerquest-dev' 
    if not key.exists():
        run(JAVA/'bin/keytool.exe','-genkeypair','-keystore',key,*passargs,'-alias',alias,'-keyalg','RSA','-keysize','2048','-validity','10000','-dname',('CN=RacerQuest' if release else 'CN=RacerQuest Development'))
    dist=ROOT/'dist'; dist.mkdir(exist_ok=True); aligned=BUILD/'aligned.apk'
    run(bt/'zipalign.exe','-f','-p','4',unsigned,aligned)
    output=dist/('RacerQuest-release.apk' if release else 'RacerQuest-development.apk')
    run(JAVA/'bin/java.exe','-jar',bt/'lib/apksigner.jar','sign','--ks',key,'--ks-pass',signerpass,'--ks-key-alias',alias,'--out',output,aligned)
    run(JAVA/'bin/java.exe','-jar',bt/'lib/apksigner.jar','verify','--verbose',output)
    print(output)
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--native-only',action='store_true')
    parser.add_argument('--all-native-targets',action='store_true',help='Also build validation tools and test executables')
    parser.add_argument('--release',action='store_true',help='Build a non-debuggable sideload APK without capture')
    args=parser.parse_args()
    native(all_targets=args.all_native_targets, release=args.release)
    if not args.native_only: apk(args.release)
