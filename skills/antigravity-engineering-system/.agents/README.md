# Antigravity Engineering System

A rules, skills and custom-agents toolkit for Google Antigravity, designed around Gemini 3.8 Flash.
Status: built from the official Antigravity docs (read 2026-11-22). Validated by the included static checker. NOT yet run inside Antigravity by the author. See COMPATIBILITY.md.

## 1. Install
1. Back up any existing `.agents/` directory: `mv .agents .agents.bak`. The ZIP replaces it. Your own `mcp_config.json`, `hooks.json`, `skills.json`, `rules.json`, `agents.json` or `plugins.json` inside the old `.agents/` are not in this ZIP. Copy them back if you need them.
2. Extract at the repository root (the folder that contains `.git`):
   - Linux or macOS: `unzip antigravity-engineering-system.zip`
   - Windows PowerShell: `Expand-Archive antigravity-engineering-system.zip -DestinationPath .`
3. Result: `<repo>/.agents/` with `AGENTS.md`, `agents/`, `rules/`, `skills/`, `README.md`, `COMPATIBILITY.md`. Nothing is written outside `.agents/`.
4. Check it: `python3 .agents/skills/diagnose-installation/scripts/validate.py`. Expect `RESULT: PASS`.
5. Load it: start a new conversation (CLI: `/skills reload`). Antigravity rereads rules and skills before each turn.
6. Optional: commit `.agents/` to share it. Runtime state goes to `.antigravity-work/`, which ignores itself.

The toolkit is repository-local. Paths inside skills assume `.agents/` at the repository root. A global install into `~/.gemini/config/` is not supported as shipped.

## 2. What is inside
- `AGENTS.md`: always-on engineering policy (about 1,000 tokens). Applies to every agent.
- `rules/`: 13 small rules. Four load by model decision (orchestration protocol, context management, git safety, secure coding minimum). Nine load by file glob (Go, Rust, Python, JS and TS, C and C++, Java, SQL migrations, Docker and CI, API contracts).
- `agents/`: 10 custom agents.
- `skills/`: 14 engineering skills, 6 workflow skills, 3 support skills (`task-state-protocol`, `verification-protocol`, `diagnose-installation`).

| Agent | Role | Can edit | Tools |
|---|---|---|---|
| `principal-orchestrator` | Lifecycle, specs, delegation, gates | `.antigravity-work/` only | read, search, run, edit, invoke_subagent |
| `software-architect` | Design and plan | `DESIGN.md`, `PLAN.md` | read, search, run, edit |
| `implementation-engineer` | Production code | owned files | read, search, run, edit |
| `senior-code-reviewer` | Independent review | nothing | read, search, run |
| `security-auditor` | Security audit | nothing | read, search, run |
| `test-engineer` | Tests | test files | read, search, run, edit |
| `debugging-specialist` | Root cause | nothing | read, search, run |
| `performance-engineer` | Profiling and analysis | nothing | read, search, run |
| `documentation-engineer` | Docs and doc comments | doc files | read, search, run, edit |
| `devops-engineer` | Build, Docker, CI, release checks | build and CI files | read, search, run, edit |

Reviewers, auditors, debugger and performance engineer have no edit tool. Their independence is enforced by configuration, not only by instruction.

## 3. Use it

### Start a task (recommended)
Use workflow skills. Each is a skill, so it works as a slash command in the Antigravity App and CLI, and by name on every surface.
```
/new-feature   Add per-user rate limiting to the /upload endpoint (100 requests per hour)
/fix-bug       Login fails with a 500 when the email has a plus sign
/review-code   Review the changes on this branch against main
/audit-security  Audit the payments module
/refactor-code Split services/billing.go into smaller units without behavior change
/prod-readiness  Assess this repository for release
```
In the IDE, or if a slash command does not appear, write: `Run the skill new-feature for: <task>`.
The workflow tells the main agent to act as `principal-orchestrator`. Select that agent as the main agent when your surface offers an agent picker (CLI: `/agents`), or write: `Act as the agent defined in .agents/agents/principal-orchestrator.md. Run the skill new-feature for: <task>`.

### Invoke one specialist
- Ask the main agent: `Use the subagent senior-code-reviewer to review the current git diff.` The parent starts it with invoke_subagent.
- CLI: `/agents`, then pick a custom agent as the primary agent.
- Message an already running subagent with `@name your message`.

### Invoke one skill
`/code-review`, `/debugging`, `/security-auditing`, and so on (App and CLI), or mention the skill by name in the prompt. The agent also selects skills by itself from their descriptions.

### Other built-in commands that combine well
`/plan` before large tasks. `/compact` at phase boundaries after STATE.md is written. `/swarm` (all plans, preview, uses quota fast) for broad, independent work such as test repair across packages. Tell the swarm coordinator to follow AGENTS.md and give each worker disjoint files.

## 4. How the agents coordinate
```
user request
  -> principal-orchestrator: task folder, git baseline, CONTEXT.md, TASK.md (R1..Rn)
  -> software-architect: DESIGN.md, PLAN.md (work units, at most 5 files each)
  -> orchestrator: OWNERSHIP.md, parallelism test
  -> test-engineer (red) -> implementation-engineer (green), one unit at a time
  -> orchestrator: verification (real commands, exit codes) -> VERIFY.md
  -> senior-code-reviewer (+ security-auditor, performance-engineer by trigger), fresh context, read-only
  -> fix loop (maximum 3 per finding) -> final gate: every R mapped to evidence, full git diff read
```
- Shared state is files in `.antigravity-work/<task-id>/`. Agents pass paths, not file contents.
- Subagents start with an empty context, so every brief is self-contained and short.
- Only the orchestrator delegates, writes STATE.md and OWNERSHIP.md, and closes tasks.
- No two agents edit the same file in the same phase. Parallel units need disjoint ownership and no shared interfaces, lockfiles or fixtures. Otherwise they run in sequence, or in an isolated worktree via the `branch` workspace option.
- Escalation uses an ESCALATE block after two failed attempts, an unconfirmed assumption, a conflict, or a unit above 5 files.
- A new conversation resumes from STATE.md. See `task-state-protocol`.

## 5. Approvals
Enforced by Antigravity (documented): each agent has `commandExecutionPolicy: sandbox`. Subagents inherit the parent's allowed command prefixes, file scopes and sandbox settings. Tool approval requests bubble up to the main UI. In the CLI press Alt+J to jump to the next waiting approval and Ctrl+K to approve it.
Enforced by instruction (AGENTS.md S2): the agent must ask before git push, force, reset --hard, clean, rebase, deleting files, real database changes, installing or upgrading dependencies, network calls sending repository data, editing secrets or CI credentials, and sudo.
Instruction-level rules depend on the model following them. Keep Antigravity's own approval prompts on for destructive commands.

## 6. Gemini 3.8 Flash settings
- Thinking level: choose High for orchestrator, architect, reviewer, security and debugging conversations. Medium for implementation and tests. Low for mechanical documentation edits. Whether subagents inherit your level is not documented, so set it before you start.
- Keep conversations to one task. Run `/compact` or start a new conversation after each phase. State survives in files.
- Prefer sequential execution. Use parallel work only for read-only analysis or disjoint files.

## 7. Customize
- Thresholds (5 files, 200 lines, 3 fix loops): edit `AGENTS.md` and `rules/orchestration-protocol.md`.
- Add a stack rule: copy `rules/lang-go.md`, change `globs` and the bullets. Keep `trigger` valid and quote globs that start with `*`.
- Add a skill: `skills/<name>/SKILL.md` with `description` (third person, say when to use it). Folders must sit directly inside `skills/`.
- Add an agent: `agents/<name>.md`. Use only tool names `view_file`, `replace_file_content`, `grep_search`, `run_command`, `invoke_subagent`. A wrong tool name can hang the subagent.
- Change the model tier per agent with `model: flash` or `pro`. Default is `inherit`. Wider command freedom: `commandExecutionPolicy: auto`.
- Shared team skills or rules outside this folder: a `skills.json` or `rules.json` manifest in `.agents/` (see Antigravity docs, Customization discovery).
- After any edit run `validate.py`.

## 8. Troubleshooting
| Symptom | Cause and fix |
|---|---|
| Rule not applied | Frontmatter missing or `trigger` invalid (camelCase). Antigravity discards it silently. Run `validate.py`. |
| Skill not listed | Folder nested too deep, no `SKILL.md`, or no `description`. New conversation or `/skills reload`. |
| Skill not used | Mention it by name, or sharpen its `description`. |
| Custom agent missing | Check `/agents` (CLI) or Settings, Customizations (App). File must be `agents/<name>.md` with `name` and `description`. |
| Subagent hangs | Unmapped tool name in `tools`. Fix the list. Known documented issue. |
| Command blocked | Sandbox policy or network limits. Raise the policy for that agent or run the check yourself. Agents must report NOT RUN, not guess. |
| Agent edits outside its scope | Check OWNERSHIP.md exists. Remind: "Obey AGENTS.md S6". Reviewers cannot edit by design. |
| Context too large | Settings, Customizations shows token use. Rules over 24 KB are truncated. Always-on rules share a 20,000-token budget. Run `/compact`. |
| `python3` not found | Use `python`, or the manual checks in skill `diagnose-installation`. The agents themselves do not need Python. |
| Swarm out of quota | Each swarm worker is its own agent. Prefer the sequential workflows. |
| Two agents conflict on files | Sequence the units, or start the second with the `branch` workspace option. |
