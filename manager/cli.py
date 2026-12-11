"""Small offline CLI for the experimental Diagnostics Manager core."""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Sequence

from .manager_core import DiagnosticsManager, ManagerError


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="diagnostics-manager")
    parser.add_argument("--root", required=True, help="local Manager data directory")
    commands = parser.add_subparsers(dest="command", required=True)

    commands.add_parser("init", help="initialize local Manager storage")

    project = commands.add_parser("project", help="manage logical projects")
    project_actions = project.add_subparsers(dest="project_action", required=True)
    project_add = project_actions.add_parser("add")
    project_add.add_argument("key")
    project_add.add_argument("display_name")
    project_actions.add_parser("list")

    device = commands.add_parser("device", help="manage anonymous installation IDs")
    device_actions = device.add_subparsers(dest="device_action", required=True)
    device_add = device_actions.add_parser("register")
    device_add.add_argument("project_id")
    device_add.add_argument("device_id")
    device_list = device_actions.add_parser("list")
    device_list.add_argument("project_id")

    ingest = commands.add_parser("ingest", help="validate and store a JSON dossier")
    ingest.add_argument("dossier")
    ingest.add_argument("--project-id")

    supervisor = commands.add_parser("ingest-supervisor", help="import a Supervisor binary journal")
    supervisor.add_argument("journal")
    supervisor.add_argument("--device-id", required=True)
    supervisor.add_argument("--project-id")

    queue = commands.add_parser("queue", help="list prioritized occurrences")
    queue.add_argument("--project-id")
    queue.add_argument("--state")
    queue.add_argument("--limit", type=int, default=100)

    occurrence = commands.add_parser("occurrence-state", help="update a support queue state")
    occurrence.add_argument("occurrence_id")
    occurrence.add_argument("state", choices=["NEW", "ACKNOWLEDGED", "IN_PROGRESS", "RESOLVED"])

    authorize = commands.add_parser("authorize-delete", help="issue a package-specific authorization token")
    authorize.add_argument("package_id")
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    args = _parser().parse_args(argv)
    try:
        manager = DiagnosticsManager(Path(args.root))
        if args.command == "init":
            result = {"root": str(manager.root), "status": "initialized"}
        elif args.command == "project" and args.project_action == "add":
            result = manager.register_project(args.key, args.display_name)
        elif args.command == "project":
            result = manager.list_projects()
        elif args.command == "device" and args.device_action == "register":
            result = manager.register_device(args.project_id, args.device_id)
        elif args.command == "device":
            result = manager.list_devices(args.project_id)
        elif args.command == "ingest":
            result = manager.ingest(args.dossier, project_id=args.project_id)
        elif args.command == "ingest-supervisor":
            result = manager.ingest_supervisor_journal(
                args.journal, device_id=args.device_id, project_id=args.project_id
            )
        elif args.command == "queue":
            result = manager.list_occurrences(
                project_id=args.project_id, state=args.state, limit=args.limit
            )
        elif args.command == "occurrence-state":
            manager.update_occurrence_state(args.occurrence_id, args.state)
            result = {"occurrence_id": args.occurrence_id, "state": args.state}
        elif args.command == "authorize-delete":
            result = manager.authorize_local_deletion(args.package_id)
        else:
            raise ManagerError("unsupported command")
        print(json.dumps(result, ensure_ascii=False, indent=2))
        return 0
    except (ManagerError, OSError, ValueError) as exc:
        print(json.dumps({"error": str(exc)}, ensure_ascii=False), file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
