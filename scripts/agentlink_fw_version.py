"""
PlatformIO pre-build script for the AgentLink firmware-update builds: AGENTLINK_FW_VERSION, the
version embedded in the image's app description (esp_app_desc.version) and sent as `dev.fw` in
hello. Core's `agentlink ota` reads that field from the image it sends and compares it with the
next hello's `fw` to tell an update from a rollback, and picks the delta base by it, so every build
must have its own: "<version>-agentlink+<short sha>", plus ".d<HHMMSS>" when the tree has changes
(31 characters at most, the field's size). Only the translation units that name the macro get it,
so a new commit rebuilds one file.
"""

import datetime
import os
import subprocess
import sys

MAX_LEN = 31  # esp_app_desc_t.version is char[32]


def git(project_dir, args):
    try:
        return subprocess.check_output(['git', *args], text=True, stderr=subprocess.PIPE,
                                       cwd=project_dir).strip()
    except (OSError, subprocess.CalledProcessError) as e:
        print(f'WARNING [agentlink_fw_version.py]: git {" ".join(args)} failed: {e}', file=sys.stderr)
        return None


def fw_version(project_dir, base):
    sha = git(project_dir, ['rev-parse', '--short=7', 'HEAD']) or 'unknown'
    version = f'{base}-agentlink+{sha}'
    status = git(project_dir, ['status', '--porcelain', '--untracked-files=no', '--ignore-submodules=dirty'])
    if status is None or status:
        version += '.d' + datetime.datetime.now().strftime('%H%M%S')
    version = ''.join(c for c in version if c not in '"\\')
    return version[:MAX_LEN]


def inject(env):
    import configparser

    project_dir = env['PROJECT_DIR']
    config = configparser.ConfigParser()
    config.read(os.path.join(project_dir, 'platformio.ini'), encoding='utf-8')
    base = config.get('crosspoint', 'version', fallback='0.0.0')
    version = fw_version(project_dir, base)

    def add_version(build_env, node):
        if b'AGENTLINK_FW_VERSION' not in node.srcnode().get_contents():
            return node
        version_env = build_env.Clone()
        version_env.Append(CPPDEFINES=[('AGENTLINK_FW_VERSION', f'\\"{version}\\"')])
        return version_env.Object(node)

    env.AddBuildMiddleware(add_version)
    print(f'AgentLink firmware version: {version}')


try:
    Import('env')  # noqa: F821  # type: ignore[name-defined]
    inject(env)  # noqa: F821  # type: ignore[name-defined]
except NameError:
    print(fw_version(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), '0.0.0'))
