---
name: diagnose-installation
description: "Checks that this .agents installation follows documented Antigravity conventions: frontmatter, rule triggers, skill and agent fields, tool names, nesting depth, size limits and internal references. Use after installing or editing the toolkit, or when a rule, skill or agent does not load."
---
# Diagnose installation

## Step 1: run the validator
From the repository root run:
`python3 .agents/skills/diagnose-installation/scripts/validate.py --help`
then
`python3 .agents/skills/diagnose-installation/scripts/validate.py`
(use `python` if `python3` does not exist; add `--json` for machine output). The script is read-only and uses only the Python standard library.
Exit code 0 means no FAIL. Fix every FAIL. Read every WARN.

## What it checks
- Rules: frontmatter present, `trigger` is one of always_on, model_decision, glob, manual; `description` for model_decision; `globs` for glob; globs starting with `*` are quoted; file at most 24,000 bytes; no markdown files nested below `rules/`.
- Skills: one folder level, `SKILL.md` present, frontmatter parses, `description` present, `name` lowercase with hyphens and equal to the folder name.
- Agents: `name` and `description`, `tools` limited to documented tool names, `model` in inherit, flash, pro, `commandExecutionPolicy` in off, auto, eager, sandbox, referenced skills exist.
- Frontmatter YAML pitfalls: unquoted values containing a colon and a space.
- References: skill, agent and rule names mentioned in backticks after the words skill, agent or rule, and `.agents/` paths, all exist.
- Duplicates: repeated skill or agent names, long identical lines across files.

## Step 2: confirm in the product (manual)
- Antigravity App: Settings, then Projects, select the project, then Customizations. Skills, Rules and Custom Agents must be listed.
- Antigravity CLI: run `/skills` for skills, `/agents` for custom agents. After adding files run `/skills reload` or start a new conversation.
- Antigravity IDE: open the agent side panel menu, then Customizations, and check the Rules and Skills tabs.
- Ask the agent: "List the skills, rules and custom agents you can see." Compare with the files.

## If the validator cannot run
Check by hand: every file under `rules/` starts with `---`, a valid `trigger:` line and `---`; every `skills/<name>/SKILL.md` starts with frontmatter containing `description:`; every `agents/<name>.md` has `name:`, `description:` and a `tools:` list using only view_file, replace_file_content, grep_search, run_command, invoke_subagent.
