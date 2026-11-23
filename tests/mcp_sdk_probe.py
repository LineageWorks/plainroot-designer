#!/usr/bin/env python3
"""Exercise a Designer window opened with tests/settings.json via MCP SDK 1.25."""

import argparse
import asyncio
import os
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def exercise(binary, socket, preview_marker):
    env = {key: os.environ[key] for key in ("LD_LIBRARY_PATH", "XDG_DATA_DIRS") if key in os.environ}
    parameters = StdioServerParameters(command=binary, args=["--mcp-stdio", socket], env=env)
    async with stdio_client(parameters) as streams:
        async with ClientSession(*streams) as session:
            hello = await session.initialize()
            assert hello.protocolVersion in ("2025-11-25", "2025-06-18")
            tools = await session.list_tools()
            assert {tool.name for tool in tools.tools} == {
                "designer_read", "designer_propose", "designer_proposal_status",
            }

            async def call(tool, args):
                result = await session.call_tool(tool, args)
                assert not result.isError and result.structuredContent is not None, result.content
                return result.structuredContent

            async def outcome(request_id, expected):
                for _ in range(120):
                    result = await call("designer_proposal_status", {"requestId": request_id})
                    if result["status"] == expected:
                        return result
                    assert result["status"] == "pending", result
                    await asyncio.sleep(0.25)
                raise TimeoutError(f"{request_id} still pending")

            before = await call("designer_read", {})
            assert [(node["id"], node["label"]) for node in before["nodes"][:3]] == [
                (1, "Appearance"), (2, "Display name"), (3, "Dark theme"),
            ]
            first_page = await call("designer_read", {"limit": 1})
            assert first_page["nodes"] == before["nodes"][:1] and first_page["nextOffset"] == 1

            def draft(request_id, base, *edits):
                return {"requestId": request_id, "documentId": base["documentId"],
                        "baseRevision": base["baseRevision"], "edits": edits}

            def rename(label, node_id=1):
                return {"kind": "rename", "nodeId": node_id, "label": label}

            invalid = draft("sdk-invalid", before, rename("Must never appear"), rename("Unknown", 99))
            assert (await call("designer_propose", invalid))["status"] == "invalid"
            rejected = draft("sdk-reject", before, rename("Rejected appearance"))
            assert (await call("designer_propose", rejected))["status"] == "pending"
            print("Reject sdk-reject in Designer.", flush=True)
            await outcome("sdk-reject", "rejected")
            assert await call("designer_read", {}) == before

            accepted = draft("sdk-accept", before, rename("Agent appearance"),
                             {"kind": "move", "nodeId": 3, "parentId": 0, "beforeId": 2})
            assert (await call("designer_propose", accepted))["status"] == "pending"
            print("Review sdk-accept in Designer.", flush=True)
            if preview_marker:
                for _ in range(120):
                    if Path(preview_marker).is_file():
                        break
                    await asyncio.sleep(0.25)
                else:
                    raise TimeoutError("waiting for the rendered proposal preview")
                assert await call("designer_read", {}) == before
                assert (await call("designer_proposal_status", {"requestId": "sdk-accept"}))["status"] == "pending"
            print("Accept sdk-accept in Designer.", flush=True)
            await outcome("sdk-accept", "accepted")
            after = await call("designer_read", {})
            assert after["baseRevision"] == before["baseRevision"] + 1
            assert [(node["id"], node["label"]) for node in after["nodes"][:3]] == [
                (1, "Agent appearance"), (3, "Dark theme"), (2, "Display name"),
            ]
            duplicate = await call("designer_propose", accepted)
            assert duplicate["status"] == "accepted" and duplicate["duplicate"]
            assert await call("designer_read", {}) == after

            stale = draft("sdk-stale", after, rename("Owner edits win"))
            assert (await call("designer_propose", stale))["status"] == "pending"
            print("Save and undo once in Designer.", flush=True)
            await outcome("sdk-stale", "stale")
            undone = await call("designer_read", {})
            assert undone["baseRevision"] == after["baseRevision"] + 1
            assert undone["nodes"] == before["nodes"]
            assert (await call("designer_propose", accepted))["status"] == "accepted"
            assert await call("designer_read", {}) == undone
            print("MCP preview, accept, reject, stale, duplicate and grouped undo passed.", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("socket")
    parser.add_argument("--preview-marker")
    args = parser.parse_args()
    asyncio.run(exercise(args.binary, args.socket, args.preview_marker))
