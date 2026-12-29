import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '../host'))
from sessions import Sessions


class Test(unittest.TestCase):
    def play(self, *events):
        s = Sessions()
        for t, e in enumerate(events):
            s.event(*e[:2], tool=e[2] if len(e) > 2 else None, agent=len(e) > 3, now=t)
        return s, len(events)

    def check(self, expected, *events):
        s, t = self.play(*events)
        self.assertEqual(s.display(t), expected)

    def test_turn(self):
        self.check('I')
        self.check('W', ('a', 'UserPromptSubmit'))
        self.check('W', ('a', 'UserPromptSubmit'), ('a', 'PreToolUse', 'Bash'))
        self.check('D', ('a', 'UserPromptSubmit'), ('a', 'Stop'))
        self.check('I', ('a', 'UserPromptSubmit'), ('a', 'Interrupt'))
        self.check('I', ('a', 'UserPromptSubmit'), ('a', 'SessionEnd'))

    def test_permission(self):
        ask = ('a', 'UserPromptSubmit'), ('a', 'PreToolUse', 'Bash'), ('a', 'PermissionRequest', 'Bash')
        self.check('P', *ask)
        self.check('W', *ask, ('a', 'PostToolUse', 'Bash'))
        self.check('P', ('a', 'PreToolUse', 'AskUserQuestion'))

    def test_two_sessions(self):
        self.check('W', ('a', 'UserPromptSubmit'), ('b', 'UserPromptSubmit'), ('a', 'Stop'))
        self.check('D', ('a', 'UserPromptSubmit'), ('b', 'UserPromptSubmit'), ('a', 'Stop'), ('b', 'Stop'))
        self.check('P', ('a', 'PermissionRequest'), ('b', 'UserPromptSubmit'))

    def test_background_agent_after_the_turn(self):
        done = ('a', 'UserPromptSubmit'), ('a', 'Stop')
        self.check('D', *done, ('a', 'PostToolUse', 'Read', True))
        self.check('D', *done, ('a', 'PermissionRequest', 'Bash', True), ('a', 'PostToolUse', 'Bash', True))

    def test_expiry(self):
        s, _ = self.play(('a', 'UserPromptSubmit'), ('a', 'Stop'))
        self.assertEqual(s.display(100), 'I')
        s, _ = self.play(('a', 'UserPromptSubmit'))
        self.assertEqual(s.display(3000), 'W')
        self.assertEqual(s.display(4000), 'I')


unittest.main()
