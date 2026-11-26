"""Package the ReShade mod and its separate fork developer kit."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import zipfile
from tempfile import TemporaryDirectory

VERSION = "1.4.0"
KIT = Path(__file__).resolve().parent
RUNTIME_SHA256 = "0cee63f9c9f13f3ac909c5b4903f4dbb4b719a7ab3b4f13b0deaf83c814b94f7"
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--mods", type=Path, default=KIT/"Mods")
parser.add_argument("--out", type=Path, default=KIT/"Releases")
parser.add_argument("--bridge-repo", type=Path)
args = parser.parse_args()
mods = args.mods.resolve()
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
seven = shutil.which("7z") or str(Path(os.environ["ProgramFiles"])/"7-Zip/7z.exe")

def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()

def export_adapter(repo, port):
    files = ["apps/victory/src/run.rs", "crates/victory-hle/src/runtime.rs",
             "crates/victory-hle/src/modules/gameinput.rs", "crates/victory-hle/src/modules/lifecycle.rs",
             "crates/victory-gpu/src/host.rs", "crates/victory-gpu/src/compose.rs", "crates/victory-gpu/src/dxgi.rs"]
    files.extend(["crates/victory-gpu/src/pipeline.rs","crates/victory-gpu/src/pipeline/make.rs",
                  "crates/victory-hle/src/modules/mod.rs","crates/victory-hle/src/modules/dstorage.rs"])
    module="crates/victory-hle/src/modules/"
    added=[module+name for name in ("gameinput/pc_controls.rs","graphics_profiles.rs","title_prompts.rs",
        "title_prompts/build_icons.py","title_prompts/delta.py","title_prompts/generate_keys.py","title_prompts/icons.delta","title_prompts/rdr2-glyphs.json","title_prompts/trace_rdr2.py")]
    def git(*cmd):
        return subprocess.check_output(["git","-C",repo,*cmd])
    patch = git("diff","--binary","--full-index","HEAD","--",*files)
    for name in added:
        new=subprocess.run(["git","-C",repo,"diff","--binary","--full-index","--no-index","--","/dev/null",name],capture_output=True)
        if new.returncode!=1:
            raise RuntimeError("Missing adapter source "+name+": "+new.stderr.decode())
        patch+=new.stdout
    (port/"base").mkdir(parents=True)
    (port/"victory-wide.patch").write_bytes(patch)
    (port/"baseline.txt").write_bytes(git("rev-parse","HEAD"))
    for name in files:
        oid = git("rev-parse","HEAD:"+name).decode().strip()
        (port/"base"/oid).write_bytes(git("cat-file","blob",oid))

def archive(folder, filename):
    sums = "".join(digest(file)+"  "+file.relative_to(folder).as_posix()+"\n"
                   for file in sorted(folder.rglob("*")) if file.is_file())
    (folder/"SHA256SUMS.txt").write_text(sums,encoding="utf-8")
    candidate = folder.parent/filename
    subprocess.run([seven,"a","-t7z","-mx=7",candidate,"."], cwd=folder, check=True,stdout=subprocess.DEVNULL)
    subprocess.run([seven,"t",candidate],check=True,stdout=subprocess.DEVNULL)
    return candidate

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
            ("ReShade-BSD.txt",mods/"reshade-sdk/LICENSE.md"),
            ("Dear-ImGui.txt",mods/"reshade-sdk/deps/imgui/LICENSE.txt")]:
            shutil.copyfile(source,notices/fname)
        (notices/"Credits.txt").write_text(
            "GTA 6 UW ReShade Mod Addon, shader and adapter: GPL-3.0-or-later. VIctory and Cool Fox contributors.\n"
            "Key and mouse symbol designs referenced from the Red Dead Redemption 2 PC manual by Rockstar Games.\n"
            "ReShade by Patrick Mours and contributors: BSD 3-Clause. https://reshade.me/\n"
            "See ReShade's About tab for its bundled library notices. Dear ImGui by Omar Cornut and contributors.\n",
            encoding="ascii")
    for name in ("PcControls.cpp","Telemetry.hpp","CoolFoxPcPrompts.fx","VerifyControls.cpp","Build.cmd","Version.rc"):
        shutil.copy2(mods/name,dev/"Mods")
    for name in ("README-Addon.md","README-Adapter.md","Test-RunningFork.ps1","Build-Fork.ps1","package-addon.py"):
        shutil.copy2(KIT/name,dev)
    shutil.copy2(KIT/"README-Adapter.md",dev/"README.md")
    if args.bridge_repo:
        export_adapter(args.bridge_repo.resolve(),dev/"Porting")
    else:
        shutil.copytree(KIT/"Porting",dev/"Porting")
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
    for file in releases:
        os.replace(file,out/file.name)
        print(out/file.name, digest(out/file.name))

