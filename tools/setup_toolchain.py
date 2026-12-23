"""Install the pinned FRONTIER toolchain into .toolchain/ (see toolchain.json).

Nothing is installed system-wide. Finished steps are skipped, so it is safe to run again.

    python tools/setup_toolchain.py            everything this host needs
    python tools/setup_toolchain.py wasm       only what the browser build needs
    python tools/setup_toolchain.py native     only what the native build needs
"""

import concurrent.futures
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tarfile
import urllib.request
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOLS = ROOT / ".toolchain"
PINS = json.loads((ROOT / "toolchain.json").read_text(encoding="utf-8"))
WINDOWS = os.name == "nt"
VENV_PYTHON = TOOLS / "venv" / ("Scripts/python.exe" if WINDOWS else "bin/python")

LLVM_PROGRAMS = {
    "clang.exe", "clang++.exe", "clang-cl.exe", "lld-link.exe", "lld.exe", "llvm-ar.exe",
    "llvm-ranlib.exe", "llvm-lib.exe", "llvm-rc.exe", "llvm-mt.exe", "llvm-nm.exe",
    "llvm-symbolizer.exe", "clang-format.exe", "clang-tidy.exe", "clang-scan-deps.exe",
}


def run(*command, **kwargs):
    subprocess.run([str(part) for part in command], check=True, **kwargs)


def stamped(name, version):
    stamp = TOOLS / f"{name}.version"
    return stamp.exists() and stamp.read_text().strip() == version


def mark(name, version):
    (TOOLS / f"{name}.version").write_text(version + "\n")


def clone(url, tag, commit, destination):
    if not (destination / ".git").exists():
        run("git", "clone", "-q", "--depth", "1", "--branch", tag, url, destination)
    head = subprocess.check_output(["git", "-C", str(destination), "rev-parse", "HEAD"], text=True)
    if head.strip() != commit:
        sys.exit(f"{destination} is at {head.strip()}, expected {commit}. Move it away and retry.")


def setup_python_tools():
    pins = [f"{name}=={version}" for name, version in PINS["python"].items()]
    if stamped("venv", " ".join(pins)):
        return
    if not VENV_PYTHON.exists():
        run(sys.executable, "-m", "venv", TOOLS / "venv")
    run(VENV_PYTHON, "-m", "pip", "install", "-q", "--disable-pip-version-check", *pins)
    mark("venv", " ".join(pins))


def setup_emsdk():
    pin = PINS["emsdk"]
    if stamped("emsdk", pin["version"]):
        return
    home = TOOLS / "emsdk"
    clone("https://github.com/emscripten-core/emsdk.git", pin["version"], pin["commit"], home)
    run(sys.executable, home / "emsdk.py", "install", pin["version"])
    run(sys.executable, home / "emsdk.py", "activate", pin["version"])
    mark("emsdk", pin["version"])


def download(url, destination, algorithm, expected):
    if not destination.exists():
        partial = destination.with_suffix(".part")
        urllib.request.urlretrieve(url, partial)
        partial.replace(destination)
    with destination.open("rb") as stream:
        digest = hashlib.file_digest(stream, algorithm).hexdigest()
    if digest != expected:
        sys.exit(f"{destination.name} checksum mismatch: {digest}")


def setup_emdawnwebgpu():
    """The WebGPU bindings, at the version the pinned Emscripten vendors.

    Used as a local port: Emscripten's own download step renames a freshly unpacked folder, which
    fails with "Access is denied" on Windows machines whose virus scanner is still reading it.
    """
    pin = PINS["emdawnwebgpu"]
    if stamped("emdawnwebgpu", pin["version"]):
        return
    archive = TOOLS / "emdawnwebgpu.zip"
    download(pin["url"], archive, "sha512", pin["sha512"])
    with zipfile.ZipFile(archive) as package:
        package.extractall(TOOLS)  # Creates emdawnwebgpu_pkg/.
    mark("emdawnwebgpu", pin["version"])


def setup_vcpkg():
    pin = PINS["vcpkg"]
    if stamped("vcpkg", pin["version"]):
        return
    home = TOOLS / "vcpkg"
    clone("https://github.com/microsoft/vcpkg.git", pin["version"], pin["commit"], home)
    if WINDOWS:
        run("cmd", "/c", home / "bootstrap-vcpkg.bat", "-disableMetrics")
    else:
        run(home / "bootstrap-vcpkg.sh", "-disableMetrics")
    mark("vcpkg", pin["version"])


def setup_llvm():
    """Windows only: a portable Clang. Linux uses the apt.llvm.org packages."""
    pin = PINS["llvm-windows"]
    if stamped("llvm", pin["version"]):
        return
    archive = TOOLS / "llvm.tar.zst"
    download(pin["url"], archive, "sha256", pin["sha256"])
    run(VENV_PYTHON, "-I", __file__, "--unpack-llvm", archive, TOOLS / "llvm")
    mark("llvm", pin["version"])


def unpack_llvm(archive, destination):
    """Runs inside the venv, which has zstandard. Keeps only the tools and runtimes we use."""
    import zstandard

    with open(archive, "rb") as raw:
        reader = zstandard.ZstdDecompressor(max_window_size=1 << 31).stream_reader(raw)
        with tarfile.open(fileobj=reader, mode="r|") as tar:
            for member in tar:
                parts = pathlib.PurePosixPath(member.name).parts[1:]
                is_program = len(parts) == 2 and parts[0] == "bin" and parts[1] in LLVM_PROGRAMS
                if is_program or parts[:2] == ("lib", "clang"):
                    member.name = "/".join(parts)
                    tar.extract(member, destination, filter="data")


def main():
    if sys.argv[1:2] == ["--unpack-llvm"]:
        unpack_llvm(sys.argv[2], sys.argv[3])
        return
    scope = sys.argv[1] if len(sys.argv) > 1 else "all"
    if scope not in ("all", "wasm", "native"):
        sys.exit(__doc__)
    TOOLS.mkdir(exist_ok=True)
    setup_python_tools()
    steps = [setup_vcpkg]
    if scope != "native":
        steps += [setup_emsdk, setup_emdawnwebgpu]
    if WINDOWS and scope != "wasm":
        steps.append(setup_llvm)
    with concurrent.futures.ThreadPoolExecutor() as pool:
        for future in [pool.submit(step) for step in steps]:
            future.result()
    print(f"Toolchain ready in {TOOLS}")


if __name__ == "__main__":
    main()
