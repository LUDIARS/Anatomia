import { mkdtemp, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { expect, it } from "vitest";
import { analyze } from "../core.js";
import { describeCodeSymbol } from "../knowledge/code-symbol.js";

it("discovers C and C++ sources and headers and links calls into .hpp files", async () => {
  const root = await mkdtemp(join(tmpdir(), "anatomia-cpp-"));
  try {
    const extensions = [".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".HPP"];
    await Promise.all(extensions.map((ext, index) =>
      writeFile(join(root, `source${index}${ext}`), `int symbol${index}() { return ${index}; }\n`),
    ));
    await writeFile(join(root, "caller.cpp"), '#include "source6.hpp"\nint caller() { return symbol6(); }\n');

    const result = await analyze(root, { quiet: true, scope: { domains: false, spec: false } });

    expect(result.files).toHaveLength(extensions.length + 1);
    expect(result.projectProfile?.defaultGraphView).toBe("class");
    for (const [index, ext] of extensions.entries()) {
      const file = result.files.find(({ path }) => path === join(root, `source${index}${ext}`));
      expect(file?.functions.map((fn) => describeCodeSymbol("fixture", root, fn, "test")))
        .toEqual([expect.objectContaining({ qualifiedName: `symbol${index}`, language: "cpp" })]);
    }
    const caller = result.functions.find(({ name }) => name === "caller");
    const callee = result.functions.find(({ name }) => name === "symbol6");
    if (!caller?.id || !callee?.id) throw new Error("missing caller or header anchor");
    expect(await result.graph.edgesFrom(caller.id, "calls")).toContainEqual({
      from: caller.id,
      to: callee.id,
      kind: "calls",
    });
  } finally {
    await rm(root, { recursive: true, force: true });
  }
});
