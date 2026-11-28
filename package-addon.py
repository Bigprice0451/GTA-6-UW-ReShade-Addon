"""Package the ReShade mod and its separate fork developer kit."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import zipfile
from tempfile import TemporaryDirectory

VERSION = "1.6.0"
BASELINE = "f4608f0c5d139e0da4f9a47ecfd4be833d264a39"
KIT = Path(__file__).resolve().parent
RUNTIME_SHA256 = "0cee63f9c9f13f3ac909c5b4903f4dbb4b719a7ab3b4f13b0deaf83c814b94f7"
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--mods", type=Path, default=KIT/"Mods")
parser.add_argument("--out", type=Path, default=KIT/"Releases")
parser.add_argument("--bridge-repo", type=Path)
parser.add_argument("--export-port", type=Path, help="Export the committed host patch to an empty directory and exit")
parser.add_argument("--host-exe", type=Path, help="Optional release renderer built from --host-source")
parser.add_argument("--host-source", type=Path, help="Patched renderer source used to build --host-exe")
args = parser.parse_args()
if bool(args.host_exe) != bool(args.host_source):
    parser.error("--host-exe and --host-source go together")
mods = args.mods.resolve()
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
seven = shutil.which("7z") or str(Path(os.environ["ProgramFiles"])/"7-Zip/7z.exe")

def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()

def export_adapter(repo, port):
    def git(*args):
        return subprocess.check_output(["git", "-C", repo, *args])

    # Both endpoints are commits. Local settings and unstaged edits cannot
    # enter the public patch. Supply the original blobs needed by git apply -3.
    port.mkdir(parents=True, exist_ok=True)
    (port / "base").mkdir(exist_ok=True)
    patch = git("diff", "--binary", "--full-index", BASELINE, "HEAD", "--")
    if not patch:
        raise ValueError("No committed adapter changes against the NVIDIA baseline")
    (port / "victory-wide.patch").write_bytes(patch)
    (port / "baseline.txt").write_text(BASELINE + "\n", encoding="ascii")
    paths = git("diff", "--no-renames", "--name-only", "-z", "--diff-filter=MD", BASELINE, "HEAD")
    for path in paths.decode().split("\0"):
        if path:
            oid = git("rev-parse", BASELINE + ":" + path).decode().strip()
            (port / "base" / oid).write_bytes(git("cat-file", "blob", oid))

def archive(folder, filename):
    sums = "".join(digest(file)+"  "+file.relative_to(folder).as_posix()+"\n"
                   for file in sorted(folder.rglob("*")) if file.is_file())
    (folder/"SHA256SUMS.txt").write_text(sums,encoding="utf-8")
    candidate = folder.parent/filename
    subprocess.run([seven,"a","-t7z","-mx=7",candidate,"."], cwd=folder, check=True,stdout=subprocess.DEVNULL)
    subprocess.run([seven,"t",candidate],check=True,stdout=subprocess.DEVNULL)
    return candidate

if args.export_port:
    if not args.bridge_repo or (args.export_port.exists() and any(args.export_port.iterdir())):
        parser.error("--export-port needs --bridge-repo and an empty destination")
    export_adapter(args.bridge_repo, args.export_port)
    raise SystemExit(0)

runtime = mods/"ReShade64.dll"
if digest(runtime) != RUNTIME_SHA256:
    raise ValueError("Expected the official ReShade 6.8.0 x64 full add-on runtime")
with TemporaryDirectory(dir=out) as temp:
    main, dev = [Path(temp)/name for name in ("addon","kit")]
    (main/"Optional-Runtime").mkdir(parents=True)
    (dev/"Mods").mkdir(parents=True)
    shutil.copy2(mods/"CoolFoxControls.addon64",main)
    shutil.copy2(runtime,main/"Optional-Runtime/dxgi.dll")
    shutil.copy2(KIT/"README-Addon.md",main/"README.md")
    for path in (main,dev):
        notices = path/"Licenses"
        notices.mkdir()
        for fname,source in [
            ("GPL-3.0.txt",args.bridge_repo/"LICENSE" if args.bridge_repo else KIT/"Licenses/GPL-3.0.txt"),
            ("ReShade-BSD.txt",KIT/"Licenses/ReShade-BSD.txt"),
            ("Dear-ImGui.txt",KIT/"Licenses/Dear-ImGui.txt")]:
            shutil.copyfile(source,notices/fname)
        (notices/"Credits.txt").write_text(
            "GTA 6 UW ReShade Mod Addon, shader and adapter: GPL-3.0-or-later. VIctory and Cool Fox contributors.\n"
            "Key and mouse symbol designs referenced from the Red Dead Redemption 2 PC manual by Rockstar Games.\n"
            "ReShade by Patrick Mours and contributors: BSD 3-Clause. https://reshade.me/\n"
            "See ReShade's About tab for its bundled library notices. Dear ImGui by Omar Cornut and contributors.\n",
            encoding="ascii")
    for name in ("PcControls.cpp","Telemetry.hpp","PromptClick.hpp","MenuNavigation.hpp","RendererMenu.hpp","CoolFoxPcPrompts.fx","VerifyControls.cpp","Build.cmd","Version.rc"):
        shutil.copy2(KIT/"Mods"/name,dev/"Mods")
    for name in ("README-Addon.md","README-Adapter.md","README-Host.md","Test-RunningFork.ps1","Build-Fork.ps1","package-addon.py"):
        shutil.copy2(KIT/name,dev)
    shutil.copy2(KIT/"README-Adapter.md",dev/"README.md")
    shutil.copytree(KIT/"Porting",dev/"Porting")
    if args.bridge_repo:
        export_adapter(args.bridge_repo.resolve(),dev/"Porting-NVIDIA")
    else:
        shutil.copytree(KIT/"Porting-NVIDIA",dev/"Porting-NVIDIA")
    releases = [archive(main,f"GTA-6-UW-ReShade-Addon-{VERSION}-x64.7z"),
                archive(dev,f"GTA-6-UW-ReShade-Developer-Kit-{VERSION}.7z")]
    nexus = Path(temp)/f"GTA-6-UW-ReShade-Addon-{VERSION}-x64-Nexus.zip"
    with zipfile.ZipFile(nexus, "w", compression=zipfile.ZIP_DEFLATED) as package:
        for item in sorted(main.rglob("*")):
            if item.is_file():
                package.write(item, item.relative_to(main).as_posix())
    with zipfile.ZipFile(nexus) as package:
        if package.testzip() is not None:
            raise ValueError("Nexus ZIP failed its integrity check")
    releases.append(nexus)
    if args.host_exe:
        host = Path(temp)/"host"
        (host/"scripts").mkdir(parents=True)
        shutil.copy2(args.host_exe, host/"victory.exe")
        shutil.copy2(args.host_source/"scripts/play-foxhound.ps1", host/"scripts")
        shutil.copy2(args.host_source/"bindings.ini", host)
        shutil.copy2(args.host_source/"LICENSE", host)
        shutil.copy2(KIT/"README-Host.md", host/"README.md")
        releases.append(archive(host, f"GTA-6-UW-VIctory-NVIDIA-Host-{VERSION}-x64.7z"))
    for file in releases:
        os.replace(file,out/file.name)
        print(out/file.name, digest(out/file.name))

