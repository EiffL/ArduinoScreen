#!/usr/bin/python3
"""Claude Code hook: passes the event name to the screen service and exits at once.

Only the session id, event name, tool name and "is it a subagent" are passed on:
never the prompt, the commands or the files. Prints nothing and never fails, so it
cannot disturb Claude Code.
"""
import json, os, socket, sys

try:
    e = json.load(sys.stdin)
    message = {'session': e.get('session_id'), 'event': e.get('hook_event_name'),
               'tool': e.get('tool_name'), 'agent': bool(e.get('agent_id'))}
    s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    s.setblocking(False)
    s.sendto(json.dumps(message).encode(), os.path.join(os.environ['XDG_RUNTIME_DIR'], 'arduino-screen.sock'))
except Exception:
    pass
