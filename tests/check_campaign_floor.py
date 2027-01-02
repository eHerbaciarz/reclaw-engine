"""Verify the three campaign placement regressions in console startup logs.

Run with paths to level 3, 5 and 8 logs produced with OPENCLAW_STARTUP_TRACE.
"""
import argparse
from pathlib import Path
import re
import sys


# Expected support surface Y at each affected spawn X, in logical pixels.
# Level 3 uses the existing tile 646 collision surface (row 61 * 64).
# The centre is over the ladder, the right foot is over that tile.
# A live plank's top is 46 pixels above its WWD origin at either scale.
SPAWNS = {
    3: [(19892, 3856, 3904)],
    5: [
        (21737, 5325, 5418), (22105, 5261, 5354), (21220, 5389, 5482),
        (26483, 5137, 5226), (26279, 5323, 5418), (26472, 5521, 5610),
        (26281, 5708, 5802), (28247, 5585, 5674), (28256, 5776, 5866),
        (28255, 5968, 6058), (18724, 4685, 4779), (21608, 4108, 4202),
        (21862, 4108, 4202), (22023, 4491, 4586), (21686, 4749, 4842),
        (18982, 4879, 4969), (28255, 6151, 6250),
    ],
}
POINT = r'\[X: ([\d.]+), Y: ([\d.]+)\]'


def check(text, level):
    errors = []
    if f'/level{level}/worlds/world.wwd' not in text.lower():
        errors.append('Wrong campaign level')
    load, started, play = text.partition('level: world started')
    if not started or play.count('perf memory:') < 3:
        errors.append('Missing world start or post-start samples')
    for line in text.splitlines():
        if re.search(r'ERROR:|FATAL:|bad_alloc|out of memory|Failed to get raycast result down', line, re.I):
            errors.append(line[:200])
    if level == 8:
        sensors = re.findall('Gabriel switch: sensor at ' + POINT, load)
        if [(float(x), float(y)) for x, y in sensors] != [(42961, 4779)]:
            errors.append('Missing or displaced cannon switch sensor')
        return errors

    actor = 'Level3_RobberThief' if level == 3 else 'Level5_TownGuard[12]'
    rows = re.findall('Campaign floor: ' + actor + ' from ' + POINT + ' to ' + POINT, load)
    for x, y, floor_y in SPAWNS[level]:
        matches = [(float(px), float(py)) for sx, sy, px, py in rows if (float(sx), float(sy)) == (x, y)]
        # 100 px body, one pixel of separation, allow for AABB rounding.
        if len(matches) != 1 or matches[0][0] != x or abs(matches[0][1] + 51 - floor_y) > 2:
            errors.append(f'Unexpected placement at ({x}, {y}): {matches}')
    return errors


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for n in (3, 5, 8):
        parser.add_argument(f'level{n}', type=Path)
    args = parser.parse_args()
    failed = False
    for level in (3, 5, 8):
        log = getattr(args, f'level{level}')
        problems = check(log.read_text(encoding='utf-8', errors='replace'), level)
        print(f'Level {level}:', 'FAIL' if problems else 'PASS')
        for problem in problems:
            print(problem, file=sys.stderr)
        failed |= bool(problems)
    sys.exit(int(failed))
