"""Standalone original NBT target for Linux CI. No NBT Manager dependency."""
import hashlib
from pathlib import Path
import re
import shlex
import subprocess as sp

HERE = Path(__file__).resolve().parent
HMI = ["libAppFramework.A.so", "libCoreFramework.A.so", "libcpp-ne.so.4", "libc.so.3"]
SHARED = ["-m", "elf_i386", "--no-rosegment", "--disable-new-dtags",
          "--hash-style=both", "-z", "norelro", "-z", "max-page-size=4096", "-shared"]


class Target:
    def __init__(self, root, stubs):
        self.root = Path(root).resolve()
        self.bin = self.root / "bin"
        self.qnx = self.root / "i686-nbt/qnx"
        self.stubs = stubs.resolve()
        self.stubs.mkdir(parents=True, exist_ok=True)
        # Consume the release's own ABI flags, CRT and ordered runtime libraries.
        keys = ["CFLAGS", "CXXFLAGS", "LDFLAGS", "LDLIBS"]
        mk = "include $(NBT_QNX)/target.mk\nall:\n" + "".join(
            "\t@echo '$(NBT_QNX_" + key + ")'\n" for key in keys)
        result = sp.check_output(["make", "-s", "--no-print-directory", "-f", "-", "NBT_QNX=" + str(self.qnx)],
                                 input=mk, text=True)
        self.c, self.cxx, self.ld, self.libs = map(shlex.split, result.splitlines())
        self.make_stubs()

    def make_stubs(self):
        # Allowlist of dynamic imports from valinet/nbt-aacp 5901f8ab, build 126.
        # The library split is inferred. The real HMI must resolve the entire set.
        entries = {name: [] for name in HMI[:3]}
        for sym in (HERE / "plugin.imports").read_text().splitlines():
            if not re.fullmatch(r"_[A-Za-z0-9_]+", sym):
                raise ValueError(sym)
            group = 0 if "3bmw9PluginApp" in sym else 1 if "3bmw" in sym else 2
            entries[HMI[group]].append(f".globl {sym}\n.type {sym},@function\n{sym}:\n")
        for name, lines in entries.items():
            obj = self.stubs / (name + ".o")
            sp.run([self.bin/"clang", "-target", "i686-none-elf", "-x", "assembler", "-c", "-", "-o", obj],
                   input="".join(lines), text=True, check=True)
            sp.run([self.bin/"ld.lld", *SHARED, "-soname", name, obj, "-o", self.stubs/name], check=True)

    def plugin_link(self, obj, output):
        return [self.bin/"ld.lld", *SHARED, "-z", "defs", obj, "-L" + str(self.stubs),
                "-L" + str(self.qnx/"lib"), *["-l:" + name for name in HMI[:3]], "-lc", "-o", output]

    def verify(self, path, plugin=False):
        info = sp.check_output(["readelf", "-Whld", path], text=True)
        kind = "DYN" if path.suffix == ".so" else "EXEC"
        if not all(re.search(x, info) for x in ("Class: +ELF32", "little endian", "Machine: +Intel 80386",
                                                 "Type: +" + kind)):
            raise ValueError(f"Wrong ELF target: {path}")
        needed = re.findall(r"NEEDED.*?\[(.*?)\]", info)
        if "RPATH" in info or "RUNPATH" in info or "TEXTREL" in info:
            raise ValueError(f"Unexpected search path or text relocations: {path}")
        if kind == "EXEC" and "Requesting program interpreter: /usr/lib/ldqnx.so.2]" not in info:
            raise ValueError(f"Wrong QNX interpreter: {path}")
        if plugin:
            syms = sp.check_output(["readelf", "-W", "--dyn-syms", path], text=True)
            if not re.search(r"\s20\s+OBJECT\s+GLOBAL\s+DEFAULT\s+\d+\s+pluginAppInfo$", syms, re.M):
                raise ValueError(f"Bad plugin entry point: {path}")
            if needed != HMI:
                raise ValueError(f"Unexpected plugin dependencies: {needed}")
        print(path.name, "ELF32 i386", kind, needed, hashlib.sha256(path.read_bytes()).hexdigest())

    def notices(self, archive, commit):
        licenses = self.root / "share/licenses"
        for path in sorted(licenses.rglob("*")):
            if path.is_file():
                archive.write(path, "notices/toolchain/" + path.relative_to(licenses).as_posix())
        archive.writestr("BENCH-ONLY.txt", "Experimental original NBT x86 build. Unverified on hardware.\n"
                         "Do not install on a road vehicle. Test on a recoverable bench first.\n"
                         f"Source commit {commit}\nToolchain source https://github.com/NBTFoundry/toolchains/tree/v1.5.0\n")
