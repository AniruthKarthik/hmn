# Compatibility and limitations

Written 2026-11-22 from the official Antigravity documentation at antigravity.google/docs (pages: Skills, Rules, Custom subagents, Customization discovery, Choose a model, Swarm, IDE Workflows, SDK Tools).

## Tested status
- Statically validated with `validate.py` (frontmatter, triggers, tool names, references, size limits). The validator was also exercised against deliberately broken copies and caught every injected fault.
- The stack detector was run on a sample multi-language repository.
- NOT run inside Antigravity. No claim is made that agents, skills or rules load or behave as intended in the product until you confirm it (README section 1, step 4 and `diagnose-installation` step 2).

## Conventions used (documented)
| Item | Convention | Source |
|---|---|---|
| Customization root | `.agents/` (legacy `.agent/` also read) | Skills, Discovery |
| Always-on rules | `.agents/AGENTS.md`, no frontmatter | Rules |
| Rules | `.agents/rules/*.md`, flat, frontmatter with `trigger` in always_on, model_decision, glob, manual | Rules |
| Rule limits | 24,000 bytes per file, 20,000-token budget for always-on rules | Rules |
| Skills | `.agents/skills/<name>/SKILL.md`, frontmatter `name` and `description` | Skills |
| Skill invocation | Autonomous, or `/<skill-name>` in the App; CLI converts skills to slash commands | Skills |
| Custom agents | `.agents/agents/<name>.md`, frontmatter name, description, tools, mainAgent, subagent, model, commandExecutionPolicy, skills | Subagents |
| Subagent tools | documented names: view_file, replace_file_content, grep_search, run_command; invoke_subagent and define_subagent are documented as tools | Subagents |
| Workspace options for subagents | inherit, branch (Git worktree), share | Subagents |
| Workflows | Deprecated. Docs direct to skills. This toolkit ships workflows as skills | IDE Workflows, migration guide |

## Free-plan availability (per the models and swarm pages)
- Gemini 3.8 Flash: available on Free.
- Subagents and `/swarm`: all plans (swarm is a preview and consumes quota fast).
- Not used here because paid: `/boost`, `/teamwork`, Orchestrator model pairing, Gemini 4 models.
- Rules and skills pages state no plan restriction. The docs show no plan restriction for custom subagents either, but this is not stated explicitly for the Free plan. Treat as unconfirmed.
- Note: the models page lists Claude Sonnet 4.6 and Opus 4.6 on Free and Plus until 2026-11-30. The toolkit uses `model: inherit`, so it works with whatever model you select.

## Unverified or undocumented (assumptions)
1. Custom subagent loading on every surface. The page lists App, CLI and IDE but describes only App and CLI behavior.
2. Slash invocation of skills in the Antigravity IDE. Documented for App and CLI. Mention the skill by name in the IDE.
3. Selecting a custom agent as the main agent in the App and IDE UI. Documented in the CLI `/agents` panel. A text instruction fallback is provided.
4. Whether `invoke_subagent` is accepted in an agent's `tools` list. It is named as a tool in the docs, but the docs' own examples list only the other four. If the orchestrator hangs, remove that line. The workflows then fall back to role-switch mode (skill `task-state-protocol`).
5. Behavior of an agent with no `tools` field. Not documented. Every shipped agent lists tools explicitly.
6. Whether subagents inherit the selected thinking level.
7. Exact semantics of `commandExecutionPolicy: sandbox` for network access and package managers.
8. Creating new files: no documented file-creation tool exists in the subagent tool list. Agents are told to create new files with run_command and refine with replace_file_content. The SDK lists create_file and edit_file, but those identifiers are not documented for custom-agent `tools`, so they are not used.
9. Whether `skills:` entries in agent frontmatter preload skill text or only make it available.

## Deliberate omissions
- No hooks, MCP servers, plugins, sidecars or manifests. Not needed, and not safe to assume across accounts.
- No Claude Code constructs: no `.claude/`, `CLAUDE.md`, `settings.json` permissions, hook scripts or Claude slash-command files. None are read by Antigravity.
- No paid-plan features.
- No automatic pushes or installs; commits are made only by the orchestrator/main agent after verified major stages using one-line messages.

## Limitations
- Rules that tell agents to ask before risky actions are instructions, not enforcement. Use Antigravity's approval prompts as the real control.
- Quality gains come from structure (small units, evidence, independent review). They do not make Flash equal to a larger model on very hard reasoning. For a hard bug use a larger model if you have one.
- The stack detector reads manifests only. Its commands are candidates and must be verified.
- `.antigravity-work/` adds a hidden folder to the repository. It ignores itself.
- Python 3 is needed only for the two helper scripts.
- Global (home directory) install is not supported as shipped because skills reference `.agents/` paths.
