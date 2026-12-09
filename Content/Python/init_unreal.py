# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
#
# Runs when the editor starts (with the Python Editor Script Plugin on). When Epic's experimental Toolset Registry plugin is on too,
# AnimBench's agent tools and agent skills are registered, so the AI Assistant and the Unreal MCP server can use them, and
# Tools > Write Agent Instructions (AnimBench) is added (it tells agents in AGENTS.md and CLAUDE.md how to find the tools). Without
# it this does nothing.

import unreal

try:
    import toolset_registry  # noqa: F401  (Epic's Toolset Registry plugin)
except ImportError:
    toolset_registry = None

if toolset_registry is not None and hasattr(unreal, "ToolsetDefinition"):
    try:
        from animbench_toolset import toolsets as _animbench_toolsets

        if _animbench_toolsets.registration.register():
            unreal.log("AnimBench: agent toolsets registered (%s)." % ", ".join(_animbench_toolsets.TOOLSET_NAMES))
    except Exception as error:  # a broken toolset must not stop the editor's other startup scripts
        unreal.log_warning("AnimBench: the agent toolsets could not be registered: %s" % error)
    if hasattr(unreal, "AgentSkill"):
        try:
            from animbench_toolset import skills as _animbench_skills  # noqa: F401  (importing registers the skills)
        except Exception as error:
            unreal.log_warning("AnimBench: the agent skills could not be registered: %s" % error)
    try:
        from animbench_toolset import agent_setup as _animbench_agent_setup

        _animbench_agent_setup.register_menu()
        if not _animbench_agent_setup.has_instructions():
            unreal.log("AnimBench: agents connected through Unreal MCP find AnimBench's tools with list_toolsets. To tell them so, "
                       "use Tools > Write Agent Instructions (AnimBench): it adds a short section to AGENTS.md and CLAUDE.md.")
    except Exception as error:
        unreal.log_warning("AnimBench: the agent instructions menu could not be added: %s" % error)
