// The inputs of f2381c9's native/dag/__tests__/git.sh. git.mjs corrupts
// the first index deliberately, so both roots must belong to this run.
import { execFileSync } from "node:child_process";
import { mkdirSync, mkdtempSync, symlinkSync, writeFileSync } from "node:fs";
import { join } from "node:path";

export function gitRoots(scratch, env) {
  const base = mkdtempSync(join(scratch, "dag-"));
  const main = join(base, "main");
  const linked = join(base, "linked");
  const git = (cwd, ...args) => execFileSync("git", args, { cwd, env });
  const same = n => "int same(){return " + n + ";}\n";

  mkdirSync(main);
  git(main, "init", "-q");
  mkdirSync(join(main, "src"));
  writeFileSync(join(main, "tracked.cpp"), same(1));
  writeFileSync(join(main, "src/keep.cpp"), same(2));
  writeFileSync(join(main, "with space.hpp"), same(3));
  git(main, "add", ".");
  writeFileSync(join(main, ".gitignore"), "/build/\n*.cpp\n!fresh.cpp\n!module.cpp\n");
  writeFileSync(join(main, "src/.gitignore"), "*.h\n!allow.h\n");
  writeFileSync(join(main, ".git/info/exclude"), "local.cc\n");
  git(main, "add", ".gitignore", "src/.gitignore");
  git(main, "-c", "user.name=Fixture", "-c", "user.email=fixture@example.invalid", "commit", "-qm", "fixture");
  git(main, "worktree", "add", "-q", "--detach", linked);
  git(main, "worktree", "add", "-q", "--detach", "nested");
  git(main, "init", "-q", "clone");
  for (const dir of ["nested", "clone"]) writeFileSync(join(main, dir, "invalid.cc"), "@");
  writeFileSync(join(base, "outside.cc"), "@");
  mkdirSync(join(main, ".git/modules"));
  for (const name of ["main", "linked"]) {
    const root = join(base, name);
    for (const dir of ["build", "dist"]) mkdirSync(join(root, dir));
    for (const file of ["build/no.cc", "ignored.cpp", "src/no.h", "local.cc", "dist/no.cc"]) {
      writeFileSync(join(root, file), "@");
    }
    writeFileSync(join(root, "fresh.cpp"), same(4));
    writeFileSync(join(root, "src/allow.h"), same(5));
    symlinkSync("../outside.cc", join(root, "escape.cc"));
    symlinkSync("..", join(root, "loop"));
    git(root, "init", "-q", "--separate-git-dir=" + join(main, ".git/modules", name), "module");
    writeFileSync(join(root, "module/module.cpp"), same(6));
  }
  return [main, linked];
}
