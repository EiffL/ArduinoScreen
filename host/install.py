#!/usr/bin/python3
"""Install or remove the background service and the Claude Code hooks, for this user.

    host/install.py             install, or update after moving the repository
    host/install.py --remove    undo both

~/.claude/settings.json is copied to settings.json.before-screen first; other hooks
and settings in it are left alone.
"""
import json, os, shlex, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SETTINGS = os.path.realpath(os.path.expanduser('~/.claude/settings.json'))
UNIT = os.path.expanduser('~/.config/systemd/user/arduino-screen.service')
HOOK = '/usr/bin/python3 ' + shlex.quote(os.path.join(HERE, 'hook.py'))
EVENTS = ['SessionStart', 'UserPromptSubmit', 'PreToolUse', 'PermissionRequest', 'PostToolUse',
          'PostToolUseFailure', 'Stop', 'StopFailure', 'Interrupt', 'SessionEnd']


def ours(hook):
    return hook.get('command', '').rstrip("'").endswith('/host/hook.py')


def update_settings(remove):
    settings = {}
    if os.path.exists(SETTINGS):
        with open(SETTINGS) as f:
            settings = json.load(f)
        if not os.path.exists(SETTINGS + '.before-screen'):
            shutil.copy2(SETTINGS, SETTINGS + '.before-screen')
    hooks = settings.setdefault('hooks', {})
    for event in list(hooks):
        for group in hooks[event]:
            group['hooks'] = [h for h in group.get('hooks', []) if not ours(h)]
        hooks[event] = [g for g in hooks[event] if g['hooks']]
        if not hooks[event]:
            del hooks[event]
    if not remove:
        for event in EVENTS:
            hooks.setdefault(event, []).append({'hooks': [{'type': 'command', 'command': HOOK, 'timeout': 5}]})
    if not hooks:
        del settings['hooks']
    temporary = SETTINGS + '.tmp'
    with open(os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), 'w') as f:
        json.dump(settings, f, indent=2, ensure_ascii=False)
        f.write('\n')
    os.replace(temporary, SETTINGS)


def systemctl(*args, check=True):
    subprocess.run(['systemctl', '--user', *args], check=check)


def main():
    remove = '--remove' in sys.argv[1:]
    if remove:
        systemctl('disable', '--now', 'arduino-screen', check=False)
        if os.path.exists(UNIT):
            os.unlink(UNIT)
        systemctl('daemon-reload')
    else:
        os.makedirs(os.path.dirname(UNIT), exist_ok=True)
        with open(UNIT, 'w') as f:
            f.write(f'''[Unit]
Description=Shows what Claude Code is doing on the Arduino screen

[Service]
ExecStart=/usr/bin/python3 "{HERE}/screen_service.py" --link auto
Restart=on-failure
RestartSec=10

[Install]
WantedBy=default.target
''')
        systemctl('daemon-reload')
        systemctl('enable', 'arduino-screen')
        systemctl('restart', 'arduino-screen')
    update_settings(remove)
    print('Removed.' if remove else 'Installed. New Claude Code sessions will drive the screen.')


if __name__ == '__main__':
    main()
