"""Run with the x86 Release cheats build and a Contra install with loose INIs.

python tools/infantry_poison_regression.py <generalszh_c.exe> <game directory>
"""

import argparse
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

from supply_source_regression import Game


def prepare(install, root, custom):
    ini = root / 'Data/INI'
    shutil.copytree(install / 'Data/INI', ini)
    with (ini / 'Object/AmericaInfantry.ini').open('ab') as objects:
        objects.write(b"""
ObjectExtend PoisonTestShooter AmericaInfantryRanger
  WeaponSet
    Conditions = None
    Weapon = PRIMARY PoisonTestWeapon
  End
End
ObjectExtend PoisonTestDuration AmericaInfantryRanger
  Behavior = PoisonedBehavior ModuleTag_TestDuration
    PoisonDuration = 1500
  End
End
ObjectExtend PoisonTestDisabled PoisonTestDuration
  DisablePoisonedBehavior = Yes
End
ObjectExtend PoisonTestInterval PoisonTestDuration
  RemoveModule ModuleTag_TestDuration
  Behavior = PoisonedBehavior ModuleTag_TestInterval
    PoisonDamageInterval = 200
  End
End
""")
    with (ini / 'Weapon.ini').open('ab') as weapons:
        weapons.write(b"""
Weapon PoisonTestWeapon
  PrimaryDamage = 1
  AttackRange = 180
  DamageType = POISON
  DeathType = POISONED
  WeaponSpeed = 99999
  DelayBetweenShots = 10000
End
""")
    if custom:
        config = ini / 'GameData.ini'
        content = config.read_bytes().rstrip()
        assert content.endswith(b'End'), 'Expected a GameData block ending in End'
        config.write_bytes(content[:-3] + b"""
  InfantryPoisonDefaults
    PoisonDamageInterval = 250
    PoisonDuration = 2000
  End
End
""")


def check_hit(game, template, interval, duration):
    victim = game.spawn(template, 1700, 2000)
    shooter = game.spawn('PoisonTestShooter', 1650, 2000)
    initial = game.object(victim)['health']
    game.call('orders.attack', ids=[shooter], target=victim, force=True)
    for _ in range(100):
        game.step(1)
        health = game.object(victim)['health']
        if health < initial:
            break
    else:
        raise AssertionError(f'{template} missed the initial hit')
    game.call('objects.destroy', ids=[shooter], how='remove')

    ticks = []
    for frame in range(1, 100):
        game.step(1)
        current = game.object(victim)['health']
        if current < health:
            ticks.append(frame)
        health = current
    expected = list(range(interval, duration + 1, interval))
    assert ticks == expected, (template, ticks, expected)
    game.call('objects.destroy', ids=[victim], how='remove')
    print(f'{template} passed with {len(ticks)} ticks')


def check(exe, install, port, custom):
    with tempfile.TemporaryDirectory() as directory:
        prepare(install, Path(directory), custom)
        game = Game(port)
        process = subprocess.Popen([
            exe, '-useCwd', '-headless', '-noaudio', '-dataDir', install,
            f'-mcpport:{port}', '-mcpGame', 'Tournament Desert',
            '-mcpPlayers', 'FactionAmerica,FactionGLA:easy', '-mcpStartPaused',
            '-userDataLeaf', 'ContraInfantryPoisonTest', '-seed', '539', '-aiMatch',
        ], cwd=directory)
        try:
            for _ in range(150):
                if process.poll() is not None:
                    raise RuntimeError(f'Game exited with {process.returncode}')
                try:
                    state = game.call('game.status')
                except OSError:
                    time.sleep(.25)
                    continue
                if state.get('start_error'):
                    raise RuntimeError(state['start_error'])
                if state['in_game'] and state['paused']:
                    break
                time.sleep(.25)
            else:
                raise RuntimeError('Game did not start')
            interval, duration = (8, 60) if custom else (3, 90)
            check_hit(game, 'AmericaInfantryRanger', interval, duration)
            check_hit(game, 'PoisonTestDuration', interval, 45)
            check_hit(game, 'PoisonTestInterval', 6, duration)
            check_hit(game, 'PoisonTestDisabled', 1, 0)
        finally:
            if process.poll() is None:
                try:
                    game.call('game.quit')
                    process.wait(timeout=5)
                except (OSError, RuntimeError, subprocess.TimeoutExpired):
                    process.kill()
                    process.wait()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('install', type=Path)
    parser.add_argument('--port', type=int, default=47894)
    args = parser.parse_args()
    for custom in (False, True):
        check(args.exe.resolve(), args.install.resolve(), args.port, custom)
