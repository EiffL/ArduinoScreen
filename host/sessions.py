"""Turns Claude Code hook events from all sessions into one display state."""
import time

WORKING, WAITING, DONE, IDLE = 'W', 'P', 'D', 'I'
TOOL_EVENTS = {'PreToolUse', 'PostToolUse', 'PostToolUseFailure'}
ASKING_TOOLS = {'AskUserQuestion', 'ExitPlanMode'}
# Forget a state after this long without news, e.g. if a terminal was killed
EXPIRY = {WORKING: 3600, WAITING: 3600, DONE: 30}


class Sessions:
    def __init__(self):
        self.states = {}      # session id -> (state, time, state before waiting)

    def event(self, session, name, tool=None, agent=False, now=None):
        now = time.time() if now is None else now
        state, _, before = self.states.get(session, (None, 0, None))
        new = None
        if name == 'SessionEnd':
            self.states.pop(session, None)
            return
        if name == 'PermissionRequest' or (name == 'PreToolUse' and tool in ASKING_TOOLS):
            before = before if state == WAITING else state
            new = WAITING
        elif name in TOOL_EVENTS:
            if state == WAITING:
                new = before or WORKING
            elif not agent:       # background agents can outlive the turn
                new = WORKING
        elif name == 'UserPromptSubmit':
            new = WORKING
        elif name == 'Stop':
            new = DONE
        elif name in ('Interrupt', 'StopFailure', 'SessionStart'):
            new = IDLE
        if new:
            self.states[session] = (new, now, before if new == WAITING else None)
        elif state:
            self.states[session] = (state, now if state != DONE else self.states[session][1], before)

    def display(self, now=None):
        now = time.time() if now is None else now
        for s, (state, when, _) in list(self.states.items()):
            if now - when > EXPIRY.get(state, 0) and state != IDLE:
                del self.states[s]
        states = {s for s, _, _ in self.states.values()}
        return next((s for s in (WAITING, WORKING, DONE) if s in states), IDLE)
