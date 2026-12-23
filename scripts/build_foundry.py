"""Compile the original NBT suite with NBTFoundry's standalone i686 QNX target."""
import os
from pathlib import Path
import subprocess
import tempfile

import build_all as stage
import build_qnx as suite
from foundry.target import HERE, SHARED, Target

ROOT = stage.ROOT


class FoundryBuild(suite.Build):
    """Use upstream's source lists, options, checks and parallel job scheduling."""
    def __init__(self, base, log):
        self.target = Target(os.environ["NBT_TOOLCHAIN"], base / "stubs")

        def lookup(tool):
            return {"qcc": "foundry", "ntox86-ar": str(self.target.bin/"llvm-ar"),
                    "ntox86-strip": str(self.target.bin/"llvm-strip"),
                    "ntox86-nm": "nm", "ntox86-readelf": "readelf"}[tool]
        super().__init__(base/"work", base/"programs", log, min(6, os.cpu_count() or 2), lookup)
        self.out.mkdir(exist_ok=True)

    def commands(self, args, tmp):
        if args[0] != self.qcc:
            return [args]
        t = self.target
        cpp = "gcc_ntox86_cpp" in args[1]
        flags = [t.bin/("clang++" if cpp else "clang"), *(t.cxx if cpp else t.c),
                 "-I" + str(HERE/"include"), "-DHQRS_NO_SIMD"]
        rest = [a.removeprefix("-Wc,") for a in args[2:] if a != "-lang-c++"]
        if any(a.endswith(("nbt_iapgate.c", "nbt_keygen.c")) for a in rest):
            flags += ["-include", str(HERE/"include/qnx_x86.h")]
        if any(a.endswith("aa_loader.c") for a in rest):
            flags += ["-fno-builtin"]   # clang makes memcmp of strncmp; the loader imports only LOADER_IMPORTS
        if any("lwip" in a for a in rest):
            flags += ["-Diovec=iovec"]
        if "-c" in rest:
            return [[*flags, *rest]]
        i = rest.index("-o")
        output = rest[i+1]
        del rest[i:i+2]
        inputs, sources = [], []
        for a in rest:
            if a.endswith((".c", ".cpp")):
                sources.append(a)
            elif a.endswith((".a", ".o")) or a.startswith(("-l", "-L")):
                inputs.append(a)
            elif a not in ("-shared", "-nostdlib", "-Wl,-z,defs"):
                flags.append(a)
        commands, objects = [], []
        for ix, source in enumerate(sources):
            obj = tmp / f"{ix}.o"
            objects.append(obj)
            commands.append([*flags, "-c", source, "-o", obj])
        if Path(output).name == "libNbtAndroidAutoMain.so":
            commands.append(t.plugin_link(objects[0], output))
        elif "-shared" in rest:
            libs = [] if "-nostdlib" in rest else ["-z", "defs", "-L" + str(t.qnx/"lib"), "-lc"]
            commands.append([t.bin/"ld.lld", *SHARED, *objects, *inputs, *libs, "-o", output])
        else:
            commands.append([t.bin/"ld.lld", *t.ld, *objects, *inputs, *t.libs, "-o", output])
        return commands

    def must_all(self, jobs, quiet=False):
        """Go on after a failure: main() reports what is missing."""
        self.run_all(jobs, quiet)

    def run_all(self, jobs, quiet=False):
        def run(job):
            args, cwd = job
            with tempfile.TemporaryDirectory() as tmp:
                record = ""
                for cmd in self.commands(args, Path(tmp)):
                    p = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                    record += "$ " + " ".join(map(str, cmd)) + "\n" + p.stdout.decode(errors="replace")
                    if p.returncode:
                        break
                return not p.returncode, record
        results = list(self.pool.map(run, jobs))
        for ok, record in results:
            self.log.write(record)
            if not ok and "probe-" not in record.split("\n", 1)[0]:
                print(record[-6000:], flush=True)
        self.log.flush()
        return [ok for ok, _ in results]


# what this check is for: these must compile and link; the others are only reported
REQUIRED = ("libNbtAndroidAutoMain.so", "libNbtAndroidAuto.so", "nbt_knob", "nbt_btlink", "oneplus_native")


def main():
    base = ROOT / "build/foundry"
    work = base / "work"
    work.mkdir(parents=True, exist_ok=False)
    stage.fetch_nbt_aad(stage.NBT_AAD)
    s = stage.Stage(work)
    # Transport uses its own socket callbacks. The standalone headers omit netdb.h.
    stage.MBEDTLS_DISABLED.append("MBEDTLS_NET_C")
    stage.add_mbedtls(s)
    stage.add_nbt_aad(s, stage.NBT_AAD)
    stage.add_repo_sources(s)
    stage.add_ffmpeg(s)
    stage.add_carplay_deps(s)
    stage.add_wifi_deps(s)
    with (base/"build.log").open("w") as log:
        b = FoundryBuild(base, log)
        check_loader = suite.check_loader

        def loader(path, lookup):
            if path.is_file():
                check_loader(path, lookup)
        suite.check_loader = loader
        try:
            built = suite.compile_all(b, work, b.out, b.target.stubs, remote=False)
        finally:
            b.pool.shutdown()
    missing = set(stage.PROGRAMS) - {"nbt_remote", "dropbear", "sftp-server"} - set(built)
    print("not built with this toolchain:", ", ".join(sorted(missing)) or "none")
    for name in REQUIRED:
        if name not in missing:
            b.target.verify(b.out/name, name == "libNbtAndroidAutoMain.so")
    if missing & set(REQUIRED):
        raise SystemExit("required programs failed: " + ", ".join(sorted(missing & set(REQUIRED))))


if __name__ == "__main__":
    main()
