"""Check a ReClaw PSP startup log from the user's CAFTA Part 13 installation.

Usage: python tests/check_cafta13.py path/to/reclaw.log
Use --scenario curse, ambush, pirate or boat only for separate test runs started at those
triggers. The crossing scenario requires a position trace from a test copy.
This checker never reads or changes a level or console settings.
"""
import argparse
from pathlib import Path
import re
import sys


def check(text, scenario):
    errors = []
    marker = 'Loading custom level '
    _, found, run = text.rpartition(marker)
    if not found or 'cafta part 13' not in run.split('\n', 1)[0].lower():
        return ['Expected a CAFTA Part 13 custom level load']
    expected = {'original': '600,4500', 'curse': '26148,2484',
                'ambush': '20224,8079', 'boat': '19232,8110',
                'pirate': '772,12860', 'checkpoint': '543,13253', 'crossing': '19260,8090',
                'landing': '19260,8090'}
    if 'start ' + expected[scenario] + ')' not in run.split('\n', 1)[0]:
        errors.append('Wrong starting position for ' + scenario)
    start, started, play = run.partition('level: world started')
    if not started:
        errors.append('World did not start')
    for required in ('Lua: 11 of 11 scripts', 'Lua: 9 scripted actors',
                     'Plane Cave Background assigned to background',
                     'level: streamed scenery', 'level: streamed coins'):
        if required not in start:
            errors.append('Missing ' + required)
    for i in range(1, 5):
        if f'/game/images/checkedflag/frame{i:04}.pid' not in start.lower():
            errors.append(f'Missing checked flag frame {i}')
    for problem in ('FATAL:', 'bad_alloc', 'out of memory', 'NOT LOADED:', 'Lua: no pictures:',
                    'unable to render message', 'Unknown plane name:', 'Failed to create in-game Menu'):
        if problem.lower() in run.lower():
            errors.append(problem)
    if 'GameFont: building the menu letters' in play:
        errors.append('Gameplay rebuilt the menu font')
    for line in run.splitlines():
        if 'ERROR:' in line or 'Failed to get raycast result down' in line:
            errors.append(line[:200])
    misses = start.count('Failed to get raycast result down')
    if scenario == 'curse' and '/game/sounds/cursed.wav' not in play.lower():
        errors.append('Missing Curse13 sound load')
    if scenario == 'checkpoint' and '/game/sounds/flagrise.wav' not in play.lower():
        errors.append('Missing checkpoint activation')
    if scenario in ('ambush', 'crossing', 'landing'):
        spawns = re.findall(r'Custom spawn: Level13_(BearSailor|RedTailPirate) grounded at', play)
        # Six actors in the last wave land on the high ledge within the
        # original 256 px and do not produce a long-range placement record.
        expected_counts = (5, 9) if scenario == 'ambush' else (13, 15)
        if (spawns.count('BearSailor'), spawns.count('RedTailPirate')) != expected_counts:
            errors.append('Unexpected bear sailor or pirate count for ' + scenario)
    if scenario in ('crossing', 'landing'):
        trace = re.findall(r'QA \d+ player (\d+),(\d+) hp (\d+) boat (\d+) on (true|false) rope (\d+)', play)
        aboard = [(int(x), int(boat), int(rope)) for x, y, hp, boat, on, rope in trace
                  if on == 'true' and int(hp) > 0 and abs(int(y) - 8114) < 10]
        if not aboard or aboard[0][1:] != (19232, 1):
            errors.append('No trace of the player on the moored boat')
        for target in (20224, 24217, 29166, 32240):
            if not any(target <= x <= target + 200 and 0 <= x - boat <= 168 and rope > 10
                       for x, boat, rope in aboard):
                errors.append(f'Missing player aboard the moving boat near x={target}')
        if scenario == 'landing':
            landed = any(32400 <= int(x) <= 32680 and abs(int(y) - 7899) < 12
                         and int(hp) > 0 and on == 'false' and int(boat) >= 32060
                         for x, y, hp, boat, on, rope in trace)
            if not landed or '/game/sounds/flagrise.wav' not in play.lower():
                errors.append('Missing shore landing or checkpoint activation')
    samples = [int(s) for s in re.findall(r'perf memory: heap (\d+) KB', play)]
    if len(samples) < 3:
        errors.append('Expected at least three post-start memory samples')
    print(f'{scenario}: {len(samples)} samples, max {max(samples, default=0)} KiB, '
          f'{misses} initial floor misses, {play.count("Failed to get raycast result down")} later')
    return errors


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    parser.add_argument('--scenario', choices=['original', 'curse', 'ambush', 'boat', 'pirate', 'checkpoint', 'crossing', 'landing'], default='original')
    args = parser.parse_args()
    issues = check(args.log.read_text(encoding='utf-8', errors='replace'), args.scenario)
    for issue in issues:
        print(issue, file=sys.stderr)
    sys.exit(1 if issues else 0)
