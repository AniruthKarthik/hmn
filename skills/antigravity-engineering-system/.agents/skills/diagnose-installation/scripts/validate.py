#!/usr/bin/env python3
"""Validate an .agents directory against documented Antigravity conventions.

Usage: validate.py [--root PATH_TO_REPO_OR_.agents] [--json]
Read-only. Standard library only. Exit code 0 = no FAIL, 1 = at least one FAIL, 2 = usage error.
Checks only what the official docs state. WARN means "undocumented or risky", not "invalid".
"""
import argparse
import json
import os
import re
import sys

TRIGGERS = {"always_on", "model_decision", "glob", "manual"}
DOC_TOOLS = {"view_file", "replace_file_content", "grep_search", "run_command", "invoke_subagent", "define_subagent"}
MODELS = {"inherit", "flash", "pro"}
POLICIES = {"off", "auto", "eager", "sandbox"}
AGENT_KEYS = {"name", "description", "tools", "mainAgent", "subagent", "model",
              "commandExecutionPolicy", "mcpServers", "skills", "plugins"}
SKILL_KEYS = {"name", "description"}
RULE_KEYS = {"trigger", "description", "globs", "glob"}
NAME_RE = re.compile(r"^[a-z0-9]+(-[a-z0-9]+)*$")
RULE_LIMIT_BYTES = 24000

results = []


def rec(level, where, msg):
    results.append({"level": level, "where": where, "msg": msg})


def split_frontmatter(text):
    if not text.startswith("---"):
        return None, text
    lines = text.split("\n")
    if lines[0].strip() != "---":
        return None, text
    for i in range(1, len(lines)):
        if lines[i].strip() == "---":
            return lines[1:i], "\n".join(lines[i + 1:])
    return None, text


def parse_scalar(raw, where, key):
    raw = raw.strip()
    if raw == "":
        return ""
    if raw[0] in "\"'":
        q = raw[0]
        if len(raw) < 2 or raw[-1] != q:
            rec("FAIL", where, "frontmatter %s: unterminated quote" % key)
            return raw
        inner = raw[1:-1]
        if q == '"' and re.search(r'(?<!\\)"', inner):
            rec("FAIL", where, "frontmatter %s: unescaped double quote inside value" % key)
        return inner
    if ": " in raw or raw.endswith(":"):
        rec("FAIL", where, "frontmatter %s: unquoted value contains ': ' (invalid YAML). Wrap the value in double quotes" % key)
    if " #" in raw:
        rec("WARN", where, "frontmatter %s: ' #' starts a YAML comment in unquoted values" % key)
    if raw[0] in "*&!|>%@`":
        rec("FAIL", where, "frontmatter %s: unquoted value starts with '%s' (YAML indicator). Quote it" % (key, raw[0]))
    if raw.lower() in ("true", "false"):
        return raw.lower() == "true"
    return raw


def parse_front(lines, where):
    data, cur = {}, None
    for ln in lines:
        if not ln.strip() or ln.lstrip().startswith("#"):
            continue
        if "\t" in ln[: len(ln) - len(ln.lstrip())]:
            rec("FAIL", where, "frontmatter uses a tab for indentation")
        m = re.match(r"^(\s*)-\s+(.*)$", ln)
        if m and cur is not None and isinstance(data.get(cur), list):
            data[cur].append(parse_scalar(m.group(2), where, cur))
            continue
        m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)\s*:(.*)$", ln)
        if m and not ln.startswith(" "):
            key, val = m.group(1), m.group(2)
            if val.strip() == "":
                data[key] = []
                cur = key
            else:
                data[key] = parse_scalar(val, where, key)
                cur = key
            continue
        rec("WARN", where, "frontmatter line not understood by the simple parser (multi-line or nested value?): %r" % ln.strip()[:60])
    try:
        import yaml  # optional
        try:
            yaml.safe_load("\n".join(lines))
        except Exception as exc:  # noqa: BLE001
            rec("FAIL", where, "PyYAML cannot parse the frontmatter: %s" % str(exc).splitlines()[0])
    except ImportError:
        pass
    return data


def read(path):
    with open(path, "r", encoding="utf-8") as fh:
        return fh.read()


def check_rules(agents_dir):
    rdir = os.path.join(agents_dir, "rules")
    names = []
    if not os.path.isdir(rdir):
        rec("WARN", "rules/", "no rules directory")
        return names
    for dirpath, dirnames, files in os.walk(rdir):
        if dirpath != rdir:
            for f in files:
                if f.endswith(".md"):
                    rec("WARN", os.path.relpath(os.path.join(dirpath, f), agents_dir),
                        "rule nested below rules/ is ignored unless registered in .agents/rules.json")
    for f in sorted(os.listdir(rdir)):
        p = os.path.join(rdir, f)
        if not f.endswith(".md") or not os.path.isfile(p):
            continue
        where = "rules/" + f
        names.append(f[:-3])
        text = read(p)
        if len(text.encode("utf-8")) > RULE_LIMIT_BYTES:
            rec("FAIL", where, "rule exceeds 24,000 bytes and will be truncated")
        front, _ = split_frontmatter(text)
        if front is None:
            rec("FAIL", where, "missing frontmatter: Antigravity silently discards rules in rules/ without it")
            continue
        d = parse_front(front, where)
        for k in d:
            if k not in RULE_KEYS:
                rec("WARN", where, "unknown rule frontmatter key '%s'" % k)
        t = d.get("trigger")
        if t not in TRIGGERS:
            rec("FAIL", where, "invalid or missing trigger %r (allowed: %s). Rule would be discarded" % (t, ", ".join(sorted(TRIGGERS))))
            continue
        if t == "model_decision" and not d.get("description"):
            rec("FAIL", where, "model_decision requires a description")
        if t == "glob":
            g = d.get("globs", d.get("glob"))
            if not g:
                rec("FAIL", where, "glob trigger requires globs")
            elif isinstance(g, str) and g.startswith("*"):
                for ln in front:
                    if re.match(r"^globs?\s*:\s*\*", ln):
                        rec("FAIL", where, "globs starting with '*' must be quoted (YAML alias)")
    top = os.path.join(agents_dir, "AGENTS.md")
    if os.path.exists(top):
        if read(top).startswith("---"):
            rec("WARN", "AGENTS.md", "AGENTS.md should not use frontmatter (it is always active)")
        if os.path.getsize(top) > RULE_LIMIT_BYTES:
            rec("FAIL", "AGENTS.md", "exceeds 24,000 bytes")
    else:
        rec("WARN", "AGENTS.md", "missing .agents/AGENTS.md (policy file)")
    return names


def check_skills(agents_dir):
    sdir = os.path.join(agents_dir, "skills")
    names = {}
    if not os.path.isdir(sdir):
        rec("WARN", "skills/", "no skills directory")
        return names
    for d in sorted(os.listdir(sdir)):
        p = os.path.join(sdir, d)
        if not os.path.isdir(p):
            continue
        where = "skills/%s/SKILL.md" % d
        sk = os.path.join(p, "SKILL.md")
        if not os.path.isfile(sk):
            rec("FAIL", "skills/" + d, "missing SKILL.md (skills must sit one level inside skills/)")
            continue
        front, _ = split_frontmatter(read(sk))
        if front is None:
            rec("FAIL", where, "missing frontmatter")
            continue
        data = parse_front(front, where)
        for k in data:
            if k not in SKILL_KEYS:
                rec("WARN", where, "frontmatter key '%s' is not documented for Antigravity skills" % k)
        desc = data.get("description")
        if not desc or not isinstance(desc, str):
            rec("FAIL", where, "description is required")
        elif len(desc) > 1024:
            rec("WARN", where, "description longer than 1024 characters")
        name = data.get("name", d)
        if name != d:
            rec("WARN", where, "name '%s' differs from folder '%s'" % (name, d))
        if not NAME_RE.match(str(name)) or len(str(name)) > 64:
            rec("FAIL", where, "name must be lowercase letters, digits and hyphens, at most 64 characters")
        if name in names:
            rec("FAIL", where, "duplicate skill name '%s'" % name)
        names[name] = sk
    return names


def check_agents(agents_dir, skill_names):
    adir = os.path.join(agents_dir, "agents")
    names = {}
    if not os.path.isdir(adir):
        rec("WARN", "agents/", "no agents directory")
        return names
    for f in sorted(os.listdir(adir)):
        p = os.path.join(adir, f)
        if os.path.isdir(p):
            p, f = os.path.join(p, "agent.md"), f + "/agent.md"
            if not os.path.isfile(p):
                continue
        if not f.endswith(".md"):
            continue
        where = "agents/" + f
        front, body = split_frontmatter(read(p))
        if front is None:
            rec("FAIL", where, "missing frontmatter")
            continue
        d = parse_front(front, where)
        for k in d:
            if k not in AGENT_KEYS:
                rec("WARN", where, "unknown agent frontmatter key '%s'" % k)
        name, desc = d.get("name"), d.get("description")
        if not name or not isinstance(name, str):
            rec("FAIL", where, "name is required")
        else:
            if name in names:
                rec("FAIL", where, "duplicate agent name '%s'" % name)
            names[name] = p
            stem = f.split("/")[0].replace(".md", "")
            if stem != name:
                rec("WARN", where, "agent name '%s' differs from file name '%s'" % (name, stem))
        if not desc or not isinstance(desc, str):
            rec("FAIL", where, "description is required")
        tools = d.get("tools", [])
        if not isinstance(tools, list):
            rec("FAIL", where, "tools must be a list")
            tools = []
        if "tools" not in d:
            rec("WARN", where, "no tools list: default is an empty list, behavior for agents without tools is not documented")
        for t in tools:
            if t not in DOC_TOOLS:
                rec("WARN", where, "tool '%s' is not in the documented set (%s). A misspelled or unmapped tool may make the subagent hang" % (t, ", ".join(sorted(DOC_TOOLS))))
        if d.get("model", "inherit") not in MODELS:
            rec("FAIL", where, "model must be one of %s" % ", ".join(sorted(MODELS)))
        if d.get("commandExecutionPolicy", "sandbox") not in POLICIES:
            rec("FAIL", where, "commandExecutionPolicy must be one of %s" % ", ".join(sorted(POLICIES)))
        for k in ("mainAgent", "subagent"):
            if k in d and not isinstance(d[k], bool):
                rec("FAIL", where, "%s must be true or false" % k)
        for s in d.get("skills", []) or []:
            sname = str(s).split("/")[-1]
            if sname not in skill_names:
                rec("FAIL", where, "skills entry '%s' does not exist under skills/" % s)
        if not body.strip():
            rec("FAIL", where, "empty system prompt")
    return names


REF_RE = {
    "skill": re.compile(r"\bskills?\s+`([a-z0-9-]+)`"),
    "agent": re.compile(r"\bagents?\s+`([a-z0-9-]+)`"),
    "rule": re.compile(r"\brules?\s+`([a-z0-9-]+)`"),
}
PATH_RE = re.compile(r"`(\.agents/[A-Za-z0-9_./-]+)`")


def check_refs(agents_dir, repo_root, rule_names, skill_names, agent_names):
    pools = {"skill": set(skill_names), "agent": set(agent_names), "rule": set(rule_names)}
    seen_lines = {}
    for dirpath, _, files in os.walk(agents_dir):
        for f in files:
            if not f.endswith(".md"):
                continue
            p = os.path.join(dirpath, f)
            rel = os.path.relpath(p, agents_dir)
            try:
                text = read(p)
            except (OSError, UnicodeDecodeError):
                rec("WARN", rel, "unreadable as UTF-8")
                continue
            if rel in ("README.md", "COMPATIBILITY.md"):
                continue
            for kind, rx in REF_RE.items():
                for m in rx.finditer(text):
                    if m.group(1) not in pools[kind]:
                        rec("FAIL", rel, "reference to %s '%s' which does not exist" % (kind, m.group(1)))
            for m in PATH_RE.finditer(text):
                path = m.group(1).rstrip(".,;:")
                if "<" in path or "*" in path:
                    continue
                if not os.path.exists(os.path.join(repo_root, path)):
                    rec("FAIL", rel, "path '%s' does not exist" % path)
            for ln in text.split("\n"):
                s = ln.strip()
                if len(s) >= 60 and s[0] in "-*" or (len(s) >= 60 and re.match(r"^\d+\.", s)):
                    seen_lines.setdefault(s, set()).add(rel)
    for s, files in seen_lines.items():
        if len(files) > 1:
            rec("WARN", ", ".join(sorted(files)), "identical long line in several files (possible duplicate or contradictory instruction): %s..." % s[:70])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=".", help="repository root or the .agents directory (default: current directory)")
    ap.add_argument("--json", action="store_true", help="print JSON")
    args = ap.parse_args()
    root = os.path.abspath(args.root)
    if os.path.basename(root) == ".agents":
        agents_dir, repo_root = root, os.path.dirname(root)
    else:
        agents_dir, repo_root = os.path.join(root, ".agents"), root
    if not os.path.isdir(agents_dir):
        print("error: no .agents directory at " + agents_dir, file=sys.stderr)
        return 2
    rules = check_rules(agents_dir)
    skills = check_skills(agents_dir)
    agents = check_agents(agents_dir, skills)
    check_refs(agents_dir, repo_root, rules, skills, agents)
    fails = [r for r in results if r["level"] == "FAIL"]
    warns = [r for r in results if r["level"] == "WARN"]
    summary = {"agents_dir": agents_dir, "rules": len(rules), "skills": len(skills), "agents": len(agents),
               "fail": len(fails), "warn": len(warns), "results": results}
    if args.json:
        print(json.dumps(summary, indent=2))
    else:
        print("Antigravity installation check: %s" % agents_dir)
        print("rules=%d skills=%d agents=%d" % (len(rules), len(skills), len(agents)))
        for r in results:
            print("[%s] %s: %s" % (r["level"], r["where"], r["msg"]))
        print("RESULT: %s (%d FAIL, %d WARN)" % ("PASS" if not fails else "FAIL", len(fails), len(warns)))
        print("Note: this checks documented conventions only. It does not prove the toolkit runs inside Antigravity.")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
