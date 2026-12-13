#!/usr/bin/env python3
"""Invoke an AT-SPI click action by role/name and verify the target is removed."""

import argparse
import sys
import time

import pyatspi


def children(node):
    try:
        count = node.childCount
    except Exception:
        return
    for index in range(count):
        try:
            child = node.getChildAtIndex(index)
        except Exception:
            continue
        if child is not None:
            yield child


def descendants(node):
    yield node
    for child in children(node):
        yield from descendants(child)


def node_name(node):
    try:
        return node.name or ""
    except Exception:
        return ""


def role_name(node):
    try:
        return node.getRoleName()
    except Exception:
        return "invalid"


def find_frame(title):
    desktop = pyatspi.Registry.getDesktop(0)
    for app_index in range(desktop.childCount):
        try:
            app = desktop.getChildAtIndex(app_index)
        except Exception:
            continue
        if app is None:
            continue
        for node in descendants(app):
            if node.getRole() == pyatspi.ROLE_FRAME and title in node_name(node):
                return app, node
    return None, None


def wait_for_frame(title, timeout=20.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        app, frame = find_frame(title)
        if frame is not None:
            return app, frame
        time.sleep(0.2)
    raise RuntimeError(f"AT-SPI frame {title!r} did not appear")


def find_target(title, wanted_role, wanted_name):
    app, frame = wait_for_frame(title)
    for node in descendants(frame):
        if role_name(node) == wanted_role and node_name(node) == wanted_name:
            return app, frame, node
    raise RuntimeError(f"no AT-SPI node role={wanted_role!r} name={wanted_name!r}")


def target_exists(title, wanted_role, wanted_name):
    app, frame = find_frame(title)
    if frame is None:
        return False
    return any(
        role_name(node) == wanted_role and node_name(node) == wanted_name
        for node in descendants(frame)
    )


def main():
    parser = argparse.ArgumentParser(
        description="Invoke an AT-SPI click action and verify target removal."
    )
    parser.add_argument("title")
    parser.add_argument("role")
    parser.add_argument("name")
    parser.add_argument(
        "--expect-removed",
        action="store_true",
        help="require the target to disappear from the live tree after the action",
    )
    args = parser.parse_args()

    app, frame, target = find_target(args.title, args.role, args.name)
    action = target.queryAction()
    if action is None or action.nActions <= 0:
        raise RuntimeError("target does not expose an AT-SPI action")
    action_names = [action.getName(i) for i in range(action.nActions)]
    print(
        f"atspi-action: app={node_name(app)!r} frame={node_name(frame)!r} "
        f"role={args.role!r} name={args.name!r} actions={action_names!r}"
    )
    if "click" not in action_names:
        raise RuntimeError("target does not expose the ATK click action")
    invoked = bool(action.doAction(action_names.index("click")))
    print(f"atspi-action: invoked={int(invoked)}")
    if not invoked:
        raise RuntimeError("ATK action invocation returned false")

    if args.expect_removed:
        deadline = time.monotonic() + 5.0
        removed = False
        while time.monotonic() < deadline:
            if not target_exists(args.title, args.role, args.name):
                removed = True
                break
            time.sleep(0.1)
        if not removed:
            raise RuntimeError("target remained in the live AT-SPI tree")
        print("atspi-action: removed=1")
    print("atspi-action: PASS")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(f"atspi-action: FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
