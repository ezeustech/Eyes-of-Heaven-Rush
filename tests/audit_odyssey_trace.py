"""Compare two Odyssey trace logs. A matching run tally cannot mask combat drift."""
import argparse
import json
import re
from pathlib import Path


def rounds(path):
    text = path.read_text(errors="replace")
    return text.split("Odyssey: intro rendezvous ")[1:]


def unique(pattern, text):
    matches = re.findall(pattern, text)
    return matches[0] if len(matches) == 1 else None


def combat_detail(checks):
    """Distinguish isolated discrepancies from sustained animation divergence."""
    last = {}
    longest = 0
    first_action = first_damage = None
    largest_damage = 0
    for t, player, local, host, hp, target, _ in checks:
        tick = int(t)
        if local != host:
            previous, streak = last.get(player, (-1, 0))
            streak = streak + 1 if tick == previous + 1 else 1
            last[player] = tick, streak
            longest = max(longest, streak)
            if first_action is None:
                first_action = dict(tick=tick, slot=int(player), guest=local, host=host)
        if hp != target:
            largest_damage = max(largest_damage, abs(int(hp) - int(target)))
            if first_damage is None:
                first_damage = dict(tick=tick, slot=int(player), guest=int(hp), host=int(target))
    return dict(first_action=first_action, longest_action_mismatch_ticks=longest,
                first_hp=first_damage, largest_hp_difference=largest_damage)


def compare(host, guest):
    peers = host, guest
    ready = [unique(r"^(\d+), ready after", s) for s in peers]
    grades = [unique(r"Odyssey: grade (\d+), local points (\d+), outcome (-?\d+)", s)
              for s in peers]
    tallies = [unique(r"Odyssey: score (\d+), run (\d+)", s) for s in peers]
    h, g = [s.split("Odyssey: grade ")[0] for s in peers]
    checks = re.findall(r"Pair check (\d+) (\d) act (\w+)/(\w+) hp (\d+)/(\d+) error ([\d.]+)", g)
    clocks = re.findall(r"Pair clock (\d+) host (\d+) gaps (\d+) waits (\d+)", g)
    last = int(checks[-1][0]) if checks else 0
    # Controller polling can continue on one side after the last life update.
    # Include gaps from all polled frames, but only flag waits during play.
    gaps = max((int(c[2]) for c in clocks), default=None)
    waits = sum(int(c[3]) > 0 and int(c[0]) <= last for c in clocks)

    def decisions(text):
        return {(i, t): data for i, t, data in
                re.findall(r"Decision (\d) (\d+) (.*)", text) if int(t) <= last}

    a, b = decisions(h), decisions(g)
    shared = a.keys() & b.keys()
    errors = {
        "actions": sum(z[2] != z[3] for z in checks),
        "rounded_hp": sum(z[4] != z[5] for z in checks),
        "position_at_logged_precision": sum(float(z[6]) != 0 for z in checks),
        "position_over_half_unit": sum(float(z[6]) > .5 for z in checks),
        "post_correction_warnings": g.count("Pair residual"),
        "cpu_disagreements": sum(a[k] != b[k] for k in shared),
        "cpu_unpaired_samples": len(a.keys() ^ b.keys()),
        "host_cpu_takeovers": h.count("ally returned to CPU"),
        "step_gaps": gaps,
        "wait_events": waits,
    }
    cooldowns = [re.findall(r"Rush cooldown: player (\d+) ended at (\d+) ms", s)
                 for s in (h, g)]
    complete = bool(ready[0] and ready[0] == ready[1] and grades[0] and grades[1]
                    and all(x[0] == ready[0] for x in grades)
                    and tallies[0] and tallies[1] and shared and checks and clocks)
    matched = (complete and not any(errors.values()) and grades[0] == grades[1]
               and tallies[0] == tallies[1] and cooldowns[0] == cooldowns[1]
               and tallies[0][0] == grades[0][1])
    return dict(rounds=ready, grades=grades, tallies=tallies, actor_samples=len(checks),
                combat=combat_detail(checks), angle_repairs=g.count("Pair heading "),
                last_sample_tick=last, cpu_samples=len(shared), bar_repairs=g.count("Pair bars"),
                cooldowns_match=cooldowns[0] == cooldowns[1], differences=errors,
                complete=complete, matched_at_logged_precision=matched)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    args = parser.parse_args()
    h, g = rounds(args.host), rounds(args.guest)
    results = [compare(x, y) for x, y in zip(h, g)]
    print(json.dumps(dict(host_rounds=len(h), guest_rounds=len(g), reports=results), indent=2))
    if not results or len(h) != len(g) or not all(x["matched_at_logged_precision"] for x in results):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
