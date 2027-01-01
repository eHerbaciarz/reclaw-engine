"""Check a ReClaw PSP startup log from the user's CAFTA Part 13 installation.

Usage: python tests/check_cafta13.py path/to/reclaw.log
Use --scenario curse, ambush or boat only for separate test runs started at those
triggers. This checker never reads or changes a level or console settings.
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
                'ambush': '20224,8079', 'boat': '19232,8110'}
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
        if 'ERROR:' in line and 'Failed to get raycast result down' not in line:
            errors.append(line[:200])
    # Record the known unresolved ladder placement. A different miss is a regression.
    misses = [s for s in start.splitlines() if 'Failed to get raycast result down' in s]
    if len(misses) > 1 or any('X: 864.000000, Y: 12897.000000' not in s for s in misses):
        errors.append('Unexpected initial floor misses')
    if scenario == 'curse' and '/game/sounds/cursed.wav' not in play.lower():
        errors.append('Missing Curse13 sound load')
    if scenario == 'ambush' and 'Level13_BearSailor' not in play:
        errors.append('Missing Ambush01 bear sailor activity')
    samples = [int(s) for s in re.findall(r'perf memory: heap (\d+) KB', play)]
    if len(samples) < 3:
        errors.append('Expected at least three post-start memory samples')
    print(f'{scenario}: {len(samples)} samples, max {max(samples, default=0)} KiB, '
          f'{len(misses)} initial floor misses, {play.count("Failed to get raycast result down")} later')
    return errors


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    parser.add_argument('--scenario', choices=['original', 'curse', 'ambush', 'boat'], default='original')
    args = parser.parse_args()
    issues = check(args.log.read_text(encoding='utf-8', errors='replace'), args.scenario)
    for issue in issues:
        print(issue, file=sys.stderr)
    sys.exit(1 if issues else 0)
