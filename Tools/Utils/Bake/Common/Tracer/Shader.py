import os
import shutil
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
from Common import OUTPUT as TOOLS_OUTPUT, Parser, banner, fail, flash, result, size as kb, write

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "Trace.comp")
OUTPUT = os.path.join(HERE, "TraceSpv.hpp")


def main():
    Parser(__file__, "Compiles Trace.comp, the GPU shader of the scene tracer (needs glslangValidator).").parse_args()
    tool = shutil.which("glslangValidator")
    if not tool:
        fail("glslangValidator not found: install the Vulkan SDK or glslang")
    os.makedirs(TOOLS_OUTPUT, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=TOOLS_OUTPUT) as tmp:
        spv = os.path.join(tmp, "Trace.spv")
        p = subprocess.run([tool, "-V", SOURCE, "-o", spv], capture_output=True, text=True)
        if p.returncode:
            sys.stdout.write(p.stdout)
            fail("Trace.comp does not compile")
        with open(spv, "rb") as f:
            code = f.read()
    n = len(code) // 4
    words = [int.from_bytes(code[i * 4:i * 4 + 4], "little") for i in range(n)]
    out = [banner(__file__, SOURCE, "scene tracer shader: Trace", [
        ("Code", f"SPIR-V, {n} words (glslangValidator -V)"), ("Use", "built into the bakers, not into the firmware"),
        ("Size", flash(len(code)))]),
           "#include <cstddef>", "#include <cstdint>", "", "namespace pip3D", "{", "    namespace Bake", "    {",
           "        namespace Gpu", "        {", f"            inline constexpr size_t kVulkanSpvSize = {len(code)};",
           "            inline constexpr uint32_t kVulkanSpv[] = {"]
    for i in range(0, n, 6):
        out.append("                " + ", ".join("0x%08xu" % w for w in words[i:i + 6]) + ",")
    out += ["            };", "        }", "    }", "}", ""]
    write(OUTPUT, "\n".join(out))
    result(SOURCE, OUTPUT, kb(len(code)))


if __name__ == "__main__":
    main()
