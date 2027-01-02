"""Create a verified source-only snapshot, with vendored OpenXR and license notices.

An optional package report binds the snapshot to matching native/Android build
outputs after freshness checks. This is not a runtime-completeness certificate.
"""
import argparse
import hashlib
import json
import pathlib
import subprocess
import zipfile
import xml.etree.ElementTree as ET
from build import ROOT, BUILD

SUFFIXES = {".cpp", ".hpp", ".inc", ".java", ".py", ".xml", ".cmd"}
TOP = ("CMakeLists.txt", "LICENSE", "THIRD_PARTY.md",
       "dependencies.lock.json", ".clang-format")
# Named one by one: the folder also holds downloads, build output and an APK.
INSTALLER = ("App.cs", "Core.cs", "MainWindow.xaml", "app.manifest", "build.ps1",
             "README.md", "THIRD-PARTY.txt", "tests/FakeAdb.cs", "tests/InstallerTests.cs")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--package-report", type=pathlib.Path)
    args = parser.parse_args()
    contents = {}
    correspondence = None
    if args.package_report:
        package = json.loads(args.package_report.read_text())
        apk = pathlib.Path(package["artifact"])
        library = BUILD / "libracerquest.so"
        dex = BUILD / "dex/classes.dex"
        if hashlib.sha256(apk.read_bytes()).hexdigest() != package["sha256"]:
            raise RuntimeError("APK differs from its verification report")
        if hashlib.sha256(library.read_bytes()).hexdigest() != package["nativeSha256"]:
            raise RuntimeError("Current native build differs from packaged code")
        with zipfile.ZipFile(apk) as archive:
            from legal_pages import assets as legal_assets
            if any(archive.read(n)!=data for n,data in legal_assets(ROOT).items()):
                raise RuntimeError('Offline notices changed after build')
            for side in ('left','right'):
                for ext in ('.rqcm','.rqct'):
                    name='grip-'+side+ext
                    if archive.read('assets/controllers/'+name)!=(ROOT/'assets/grips'/name).read_bytes():
                        raise RuntimeError('Controller data changed after build')
            if archive.read("classes.dex") != dex.read_bytes():
                raise RuntimeError("Current Android bytecode differs from packaged code")
            if archive.read("lib/arm64-v8a/libracerquest.so") != library.read_bytes():
                raise RuntimeError("APK native library differs from current build")
            loader = BUILD / "third_party/OpenXR-SDK/src/loader/libopenxr_loader.so"
            if archive.read("lib/arm64-v8a/libopenxr_loader.so") != loader.read_bytes():
                raise RuntimeError("APK OpenXR loader differs from current build")
        manifest_path = ROOT / "android/AndroidManifest.xml"
        android = "{http://schemas.android.com/apk/res/android}"
        attributes = ET.parse(manifest_path).getroot().attrib
        if (attributes[android + "versionName"] != package["version"].removesuffix("-dev") or
                int(attributes[android + "versionCode"]) != package["versionCode"]):
            raise RuntimeError("Source/package version mismatch")
        for path in (ROOT / "native").rglob("*"):
            if path.is_file() and path.suffix in (".cpp", ".hpp", ".inc") and path.stat().st_mtime > library.stat().st_mtime:
                raise RuntimeError("Native source changed after build: " + str(path))
        for path in (ROOT / "android/src").rglob("*.java"):
            if path.stat().st_mtime > dex.stat().st_mtime:
                raise RuntimeError("Android source changed after compilation: " + str(path))
        if manifest_path.stat().st_mtime > apk.stat().st_mtime:
            raise RuntimeError("Manifest changed after packaging")
        correspondence = {key: package[key] for key in ("version", "versionCode", "sha256", "nativeSha256")}

    def add(path, name=None):
        if path.is_symlink() or not path.is_file() or not path.resolve().is_relative_to(ROOT):
            raise RuntimeError(f"Unsafe source path: {path}")
        key = name or path.relative_to(ROOT).as_posix()
        if key in contents:
            raise RuntimeError("Duplicate source entry: " + key)
        contents[key] = path.read_bytes()

    for name in TOP:
        add(ROOT / name)
    docs=ROOT/'public-docs' if (ROOT/'public-docs').exists() else ROOT
    for name in ('README.md','BUILDING.md','CHANGELOG.md','CONTRIBUTING.md','.gitignore'):
        add(docs/name,name)
    for folder in ("native", "android", "tests", "tools"):
        for path in sorted((ROOT / folder).rglob("*")):
            artwork=path.suffix=='.png' and path.is_relative_to(ROOT/'android/res')
            if path.is_file() and (path.suffix in SUFFIXES or artwork):
                if folder=='tools' and path.suffix not in ('.cpp','.hpp') and path.name not in {
                    'build.py','verify_package.py','package_source.py','legal_pages.py',
                    'generate_grips.py','generate_kemar.py','generate_sanm_tables.py','generate_vima_tables.py'}:
                    continue
                add(path)
    for name in INSTALLER:
        add(ROOT / "installer/windows" / name)
    for asset in sorted((ROOT/"assets/grips").iterdir()):
        if asset.suffix in (".rqcm",".rqct",".txt"):
            add(asset)
    for n in range(1, 4):
        add(ROOT / f"assets/audio/menu-swing-{n}.wav")
    for path in sorted((ROOT/'notices').rglob('*')):
        if path.is_file(): add(path)
    for path in sorted((docs/'media').glob('*.jpg')):
        add(path, 'media/'+path.name)
    dependencies = json.loads((ROOT / "dependencies.lock.json").read_text())
    for path in sorted((ROOT/"third_party/basis").rglob("*")):
        if path.is_file(): add(path)
    sdk = ROOT / "third_party/OpenXR-SDK"
    git = ["git", "-c", "safe.directory=" + sdk.resolve().as_posix(), "-C", str(sdk)]

    def git_output(*args):
        return subprocess.check_output([*git, *args])

    if (sdk/'.git').exists():
        if git_output('rev-parse','HEAD').decode().strip()!=dependencies['third_party/OpenXR-SDK']:
            raise RuntimeError('OpenXR revision mismatch')
        if git_output('status','--porcelain','-uno').strip():
            raise RuntimeError('OpenXR tracked modifications')
        for raw in git_output('ls-files','-z').split(b'\0'):
            if raw: add(sdk/raw.decode())
    else:
        for path in sorted(sdk.rglob('*')):
            if path.is_file(): add(path)
    contents["BUILD-SOURCE.txt"] = (
        "RacerQuest source snapshot\n\n"
        "This archive includes the pinned OpenXR SDK. Extract into a new folder and run:\n"
        "  python tools/build.py --release\n"
        "Use the Android toolchain described in BUILDING.md. No bootstrap step is needed\n"
        "for this vendored archive. Optional research checkouts can be fetched separately.\n\n"
        "This is source only. Any paired APK identity is recorded in source-manifest.json;\n"
        "pairing does not certify complete-game behavior. It excludes game files,\n"
        "test fixtures, saves, signing keys,\n"
        "machine logs and generated binaries. See BUILDING.md for signing and installation.\n"
    ).encode("utf-8")
    hashes = {name: hashlib.sha256(data).hexdigest() for name, data in sorted(contents.items())}
    digest = hashlib.sha256(json.dumps(hashes, sort_keys=True).encode()).hexdigest()
    manifest = {"kind": "source-snapshot", "sourceDigest": digest,
                "dependencies": dependencies, "files": hashes, "apkCorrespondence": correspondence}
    contents["source-manifest.json"] = (json.dumps(manifest, indent=2) + "\n").encode("utf-8")
    paired = "-apk-" + correspondence["sha256"][:12] if correspondence else ""
    destination = ROOT / "dist" / f"RacerQuest-source-{digest[:16]}{paired}.zip"
    destination.parent.mkdir(exist_ok=True)
    if not destination.exists():
        with zipfile.ZipFile(destination, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
            for name, data in sorted(contents.items()):
                entry = zipfile.ZipInfo("RacerQuest/" + name, date_time=(2020, 1, 1, 0, 0, 0))
                entry.compress_type = zipfile.ZIP_DEFLATED
                archive.writestr(entry, data)
    with zipfile.ZipFile(destination) as archive:
        if archive.testzip() or set(archive.namelist()) != {"RacerQuest/" + name for name in contents}:
            raise RuntimeError("Source archive failed integrity or inventory verification")
        for name, expected in contents.items():
            if archive.read("RacerQuest/" + name) != expected:
                raise RuntimeError("Source archive content mismatch: " + name)
    report = {"artifact": str(destination), "sourceDigest": digest, "files": len(contents),
              "bytes": destination.stat().st_size,
              "sha256": hashlib.sha256(destination.read_bytes()).hexdigest(),
              "verified": True, "apkCorrespondence": correspondence}
    (ROOT / "build/source-package.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
