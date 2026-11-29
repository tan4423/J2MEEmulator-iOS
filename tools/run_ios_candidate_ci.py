"""Manual matched UltraSleep/ Energy IPA build. No retired experiment profiles."""
import argparse
import os
import plistlib
import re
import subprocess
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
ENERGY = 'JARBOX_ENERGY_QOS'
IPA = 'J2ME-Treo-jar-cpu-audit-unsigned.ipa'
CONFIGURATIONS = ('control', 'energy')

def prepare(config, configuration, environ):
    if configuration not in CONFIGURATIONS:
        raise ValueError('invalid configuration')
    workflow = config['workflows']['jit-probe-unsigned']
    variables = workflow['environment']['vars']
    if variables != {ENERGY: '1'}:
        raise ValueError('unexpected release switches')
    scripts = workflow['scripts']
    if len(scripts) != 1 or scripts[0]['name'] != 'Build and package unsigned iPhone IPA':
        raise ValueError('build recipe changed; review runner')
    script = scripts[0]['script']
    if not isinstance(script, str) or not script.startswith('set -euo pipefail'):
        raise ValueError('invalid build recipe')
    env = {k: v for k, v in environ.items() if not k.startswith('JARBOX_')}
    env[ENERGY] = '1' if configuration == 'energy' else '0'
    return script, env

def verify_ipa(path, commit, configuration):
    if configuration not in CONFIGURATIONS:
        raise ValueError('invalid configuration')
    with ZipFile(path) as z:
        names = [n for n in z.namelist() if re.fullmatch(r'Payload/[^/]+\.app/Info\.plist', n)]
        if len(names) != 1:
            raise ValueError('expected exactly one packaged app')
        info = plistlib.loads(z.read(names[0]))
    if info.get('JarBoxBuildCommit') != commit:
        raise ValueError('packaged commit mismatch')
    expected = 'ultrasleep-1_energy-qos-' + ('1' if configuration == 'energy' else '0') + '_crop-v2-1'
    if info.get('JarBoxPerfProfile') != expected:
        raise ValueError('packaged profile mismatch')
    return expected

def main():
    import yaml
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--configuration', choices=CONFIGURATIONS, default='energy')
    p.add_argument('--plan', action='store_true', help='validate recipe and print switches only')
    a = p.parse_args()
    script, env = prepare(yaml.safe_load((ROOT / 'codemagic.yaml').read_text()), a.configuration, os.environ)
    subprocess.run(['bash', '-n'], input=script, text=True, check=True)
    print(f'{ENERGY}={env[ENERGY]}', flush=True)
    if a.plan:
        return
    if os.uname().sysname != 'Darwin':
        raise SystemExit('iOS build requires macOS')
    commit = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    subprocess.run(['bash', '-c', script], cwd=ROOT, env=env, check=True)
    print('Verified packaged profile:', verify_ipa(ROOT / IPA, commit, a.configuration))

if __name__ == '__main__':
    main()
