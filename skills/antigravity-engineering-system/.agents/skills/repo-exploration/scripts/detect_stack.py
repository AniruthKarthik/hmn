#!/usr/bin/env python3
"""Detect languages, package managers, build/test/lint tooling of a repository.

Usage: detect_stack.py [--root PATH] [--max-depth N] [--json]
Output lists CANDIDATE commands. They must be verified before use.
Standard library only. Read-only: never modifies files, never runs project code.
"""
import argparse
import json
import os
import re
import shutil
import sys

SKIP = {".git", "node_modules", "vendor", "target", "dist", "build", ".venv", "venv",
        "__pycache__", ".tox", ".mypy_cache", ".next", ".gradle", ".idea", ".antigravity-work"}

MARKERS = {
    "go.mod": ("go", "go modules"),
    "Cargo.toml": ("rust", "cargo"),
    "package.json": ("javascript/typescript", "node package"),
    "pyproject.toml": ("python", "pyproject"),
    "requirements.txt": ("python", "pip requirements"),
    "setup.py": ("python", "setuptools"),
    "Pipfile": ("python", "pipenv"),
    "pom.xml": ("java", "maven"),
    "build.gradle": ("java/kotlin", "gradle"),
    "build.gradle.kts": ("java/kotlin", "gradle kts"),
    "CMakeLists.txt": ("c/c++", "cmake"),
    "meson.build": ("c/c++", "meson"),
    "configure.ac": ("c/c++", "autotools"),
    "Makefile": ("any", "make"),
    "Dockerfile": ("container", "docker"),
    "docker-compose.yml": ("container", "compose"),
    "docker-compose.yaml": ("container", "compose"),
    "tsconfig.json": ("typescript", "tsconfig"),
    "go.work": ("go", "go workspace"),
    "buf.yaml": ("protobuf", "buf"),
}
LOCKFILES = {
    "package-lock.json": "npm", "yarn.lock": "yarn", "pnpm-lock.yaml": "pnpm", "bun.lockb": "bun",
    "bun.lock": "bun", "poetry.lock": "poetry", "uv.lock": "uv", "Pipfile.lock": "pipenv",
    "Cargo.lock": "cargo", "go.sum": "go", "gradle.lockfile": "gradle",
}
TOOLS = ["git", "go", "gofmt", "golangci-lint", "staticcheck", "govulncheck", "cargo", "rustc",
         "node", "npm", "yarn", "pnpm", "bun", "npx", "tsc", "python3", "python", "pip", "poetry",
         "uv", "pytest", "ruff", "black", "flake8", "mypy", "pyright", "pip-audit", "java", "mvn",
         "gradle", "cmake", "make", "ninja", "gcc", "g++", "clang", "clang-tidy", "cppcheck",
         "valgrind", "gdb", "lldb", "docker", "psql", "protoc", "buf", "hadolint", "shellcheck"]
CI_FILES = [".gitlab-ci.yml", "Jenkinsfile", ".circleci/config.yml", "azure-pipelines.yml"]
EXT_LANG = {".go": "go", ".rs": "rust", ".py": "python", ".ts": "typescript", ".tsx": "typescript/react",
            ".js": "javascript", ".jsx": "javascript/react", ".java": "java", ".kt": "kotlin",
            ".c": "c", ".h": "c/c++ header", ".cc": "c++", ".cpp": "c++", ".hpp": "c++ header",
            ".sql": "sql", ".proto": "protobuf", ".sh": "shell"}


def walk(root, max_depth):
    root = os.path.abspath(root)
    base = root.rstrip(os.sep).count(os.sep)
    for dirpath, dirnames, filenames in os.walk(root):
        depth = dirpath.rstrip(os.sep).count(os.sep) - base
        dirnames[:] = [d for d in dirnames if d not in SKIP and not d.startswith(".venv")]
        if depth >= max_depth:
            dirnames[:] = []
        yield dirpath, depth, dirnames, filenames


def read(path, limit=200000):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as fh:
            return fh.read(limit)
    except OSError:
        return ""


def makefile_targets(text):
    names = set(re.findall(r"^([A-Za-z0-9_.-]+)\s*:(?!=)", text, re.M))
    interesting = {"all", "build", "test", "tests", "check", "lint", "fmt", "format", "vet", "run",
                   "install", "clean", "ci", "verify", "coverage", "docker"}
    return sorted(n for n in names if n in interesting)


def analyze(root, max_depth):
    res = {"root": os.path.abspath(root), "manifests": [], "lockfiles": [], "languages": {},
           "package_scripts": {}, "make_targets": {}, "python": {}, "node": {}, "ci": [],
           "contracts": [], "database": [], "tools_present": [], "tools_missing": [],
           "candidate_commands": [], "notes": []}
    counts = {}
    for dirpath, depth, dirnames, filenames in walk(root, max_depth):
        rel = os.path.relpath(dirpath, root)
        rel = "." if rel == "." else rel
        for fn in filenames:
            p = os.path.join(dirpath, fn)
            relp = os.path.normpath(os.path.join(rel, fn))
            ext = os.path.splitext(fn)[1].lower()
            if ext in EXT_LANG:
                counts[EXT_LANG[ext]] = counts.get(EXT_LANG[ext], 0) + 1
            if fn in MARKERS:
                res["manifests"].append({"path": relp, "kind": MARKERS[fn][1], "lang": MARKERS[fn][0]})
            if fn in LOCKFILES:
                res["lockfiles"].append({"path": relp, "manager": LOCKFILES[fn]})
            if fn == "package.json":
                try:
                    data = json.loads(read(p))
                except ValueError:
                    data = {}
                deps = {}
                for k in ("dependencies", "devDependencies"):
                    deps.update(data.get(k) or {})
                res["package_scripts"][relp] = data.get("scripts") or {}
                found = [n for n in ("react", "next", "vue", "express", "fastify", "jest", "vitest",
                                     "mocha", "eslint", "prettier", "typescript", "playwright",
                                     "cypress") if n in deps]
                res["node"][relp] = {"frameworks_and_tools": found,
                                     "workspaces": bool(data.get("workspaces")),
                                     "type": data.get("type", "commonjs")}
            if fn == "Makefile":
                res["make_targets"][relp] = makefile_targets(read(p))
            if fn in ("pyproject.toml", "setup.cfg", "tox.ini", "pytest.ini", "requirements.txt", "Pipfile"):
                txt = read(p).lower()
                tools = [t for t in ("pytest", "ruff", "black", "flake8", "mypy", "pyright", "tox",
                                     "poetry", "hatch", "django", "fastapi", "flask", "sqlalchemy",
                                     "alembic") if t in txt]
                res["python"].setdefault(relp, sorted(set(tools)))
            if fn.endswith(".proto") and len(res["contracts"]) < 10:
                res["contracts"].append(relp)
            if re.match(r"(openapi|swagger).*\.(ya?ml|json)$", fn, re.I) and len(res["contracts"]) < 10:
                res["contracts"].append(relp)
            if fn.endswith(".sql") and len(res["database"]) < 10:
                res["database"].append(relp)
        for dn in dirnames:
            if dn.lower() in ("migrations", "migrate", "alembic", "flyway", "liquibase"):
                res["database"].append(os.path.normpath(os.path.join(rel, dn)) + "/")
    wf = os.path.join(root, ".github", "workflows")
    if os.path.isdir(wf):
        res["ci"] += [".github/workflows/" + f for f in sorted(os.listdir(wf)) if f.endswith((".yml", ".yaml"))]
    for f in CI_FILES:
        if os.path.exists(os.path.join(root, f)):
            res["ci"].append(f)
    res["languages"] = dict(sorted(counts.items(), key=lambda kv: -kv[1]))
    for t in TOOLS:
        (res["tools_present"] if shutil.which(t) else res["tools_missing"]).append(t)
    res["database"] = sorted(set(res["database"]))[:15]
    res["candidate_commands"] = candidates(res)
    if not res["manifests"]:
        res["notes"].append("No known manifest found within max depth. Increase --max-depth or inspect manually.")
    if len(res["manifests"]) > 3:
        res["notes"].append("Several manifests found: possible monorepo. Scope commands to the affected package.")
    return res


def candidates(res):
    out = []
    kinds = {m["kind"] for m in res["manifests"]}
    present = set(res["tools_present"])

    def add(cmd, why):
        out.append({"command": cmd, "source": why, "verified": False})

    def each(kind, cmds, source):
        for m in res["manifests"]:
            if m["kind"] == kind:
                d = os.path.dirname(m["path"]) or "."
                for c in cmds:
                    add("(in %s) %s" % (d, c), source)

    each("go modules", ["go build ./...", "go test ./...", "go vet ./..."], "go.mod")
    each("cargo", ["cargo build", "cargo test"], "Cargo.toml")
    if "node package" in kinds:
        mgr = (res["lockfiles"] and [l["manager"] for l in res["lockfiles"] if l["manager"] in ("npm", "yarn", "pnpm", "bun")] or ["npm"])[0]
        for path, scripts in res["package_scripts"].items():
            for name in ("build", "test", "lint", "typecheck", "type-check", "format:check"):
                if name in scripts:
                    run = mgr + (" test" if name == "test" and mgr in ("npm", "yarn", "pnpm") else " run " + name)
                    add("(in %s) %s" % (os.path.dirname(path) or ".", run), "package.json scripts." + name)
    if any(k in kinds for k in ("pyproject", "pip requirements", "setuptools", "pipenv")):
        flat = {t for tools in res["python"].values() for t in tools}
        if "pytest" in flat or "pytest" in present:
            add("python3 -m pytest -q", "pytest detected")
        if "ruff" in flat:
            add("ruff check .", "ruff configured")
        if "mypy" in flat:
            add("mypy .", "mypy configured")
    each("maven", ["./mvnw -q verify (or mvn -q verify if no wrapper)"], "pom.xml")
    each("gradle", ["./gradlew build (or gradle build if no wrapper)"], "gradle")
    each("gradle kts", ["./gradlew build (or gradle build if no wrapper)"], "gradle kts")
    each("cmake", ["cmake -S . -B build && cmake --build build && ctest --test-dir build"], "CMakeLists.txt")
    if "make" in kinds:
        for path, targets in res["make_targets"].items():
            for t in targets:
                if t in ("build", "test", "check", "lint", "all", "ci", "verify"):
                    add("(in %s) make %s" % (os.path.dirname(path) or ".", t), "Makefile target")
    return out


def render(res):
    lines = ["# Stack detection (CANDIDATES, verify before use)", "root: " + res["root"]]
    lines.append("languages (file counts): " + (", ".join("%s=%d" % kv for kv in res["languages"].items()) or "none"))
    lines.append("manifests:")
    lines += ["  - %s (%s)" % (m["path"], m["kind"]) for m in res["manifests"]] or ["  - none"]
    lines.append("lockfiles: " + (", ".join("%s=%s" % (l["path"], l["manager"]) for l in res["lockfiles"]) or "none"))
    if res["node"]:
        lines.append("node: " + json.dumps(res["node"]))
    if res["python"]:
        lines.append("python tooling: " + json.dumps(res["python"]))
    if res["make_targets"]:
        lines.append("make targets: " + json.dumps(res["make_targets"]))
    lines.append("ci: " + (", ".join(res["ci"]) or "none"))
    lines.append("contracts (proto/openapi): " + (", ".join(res["contracts"]) or "none"))
    lines.append("database (sql/migrations): " + (", ".join(res["database"]) or "none"))
    lines.append("tools present: " + ", ".join(res["tools_present"]))
    lines.append("tools missing: " + ", ".join(res["tools_missing"]))
    lines.append("candidate commands:")
    lines += ["  - %s   [%s]" % (c["command"], c["source"]) for c in res["candidate_commands"]] or ["  - none"]
    lines += ["note: " + n for n in res["notes"]]
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=".", help="repository root (default: current directory)")
    ap.add_argument("--max-depth", type=int, default=3, help="directory depth to scan (default: 3)")
    ap.add_argument("--json", action="store_true", help="print JSON instead of text")
    args = ap.parse_args()
    if not os.path.isdir(args.root):
        print("error: root is not a directory: " + args.root, file=sys.stderr)
        return 2
    res = analyze(args.root, args.max_depth)
    print(json.dumps(res, indent=2) if args.json else render(res))
    return 0


if __name__ == "__main__":
    sys.exit(main())
