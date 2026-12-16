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


def authority_detail(host, guest):
    """Match final hit receipts by round, tick and target. A multihit on one
    slot is committed once at its last resolved value for that step."""
    sent, applied, paths = {}, {}, {}
    duplicate = 0
    intermediate, received = {}, {}
    for m in re.finditer(r"Authority host (\d+) (\d+) (\d) (\d+) ([\d.]+) ([\d.]+) (\d) (\d)", host):
        key = m.group(1, 2, 3)
        if key in sent:
            old = sent[key]
            intermediate[key + (old[0],)] = old[1:4]
        sent[key] = m.group(4, 5, 6, 7, 8)
    for m in re.finditer(r"Authority intermediate (\d+) (\d+) (\d) (\d+) ([\d.]+) ([\d.]+) (\d)", guest):
        key = m.group(1, 2, 3, 4)
        duplicate += key in received
        received[key] = m.group(5, 6, 7)
    for m in re.finditer(r"Authority applied (\d+) (\d+) (\d) (\d+) ([\d.]+) ([\d.]+) (\w+) (\d) (\d)", guest):
        key = m.group(1, 2, 3)
        duplicate += key in applied
        applied[key] = m.group(4, 5, 6, 8, 9)
        paths[m[7]] = paths.get(m[7], 0) + 1
    agreed = sum(applied.get(k) == v for k, v in sent.items())
    return dict(slots=sorted({int(k[2]) for k in sent}),
                intermediate=len(intermediate),
                intermediate_errors=sum(intermediate.get(k) != received.get(k)
                                        for k in intermediate.keys() | received.keys()),
                native_corrections=guest.count("Authority correction "),
                held_callbacks=guest.count("Pair hold "),
                lock_overrides=guest.count("Authority lock "),
                contacts=sum(int(z[0]) for z in sent.values()), host_steps=len(sent),
                applied_steps=len(applied), agreed=agreed, paths=paths,
                suppressed=guest.count("Authority suppressed "),
                missing=len(sent.keys() - applied.keys()), unexpected=len(applied.keys() - sent.keys()),
                different=len(sent.keys() & applied.keys()) - agreed, duplicates=duplicate,
                warnings=guest.count("Authority missing "))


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

    def readers(text):
        return [(int(t), int(slot), data) for t, slot, data in
                re.findall(r"Pair input (\d+) ([01]) ([0-9a-f ]+)", text) if int(t) <= last]

    inputs = [readers(text) for text in (h, g)]
    expected = [(t, i) for t in range(1, last + 1) for i in (0, 1)]
    a, b = decisions(h), decisions(g)
    shared = a.keys() & b.keys()
    authority = authority_detail(h, g)
    # Compare event timing and normalized charge, not just the later cooldown.
    powers = [re.findall(r"Pair (erase|stop) (\d+) (\d) (\d+)", text) for text in (h, g)]
    # Draw totals can include local presentation. Compare counts as diagnostics
    # without assuming a different number of calls is a different action.
    rolls = [{int(t): int(count) for t, count in re.findall(r"Pair rolls (\d+) (\d+)", text)
              if int(t) <= last} for text in (h, g)]
    divergent = sorted(t for t in rolls[0].keys() | rolls[1].keys()
                       if rolls[0].get(t, 0) != rolls[1].get(t, 0))
    # A successful correction proves delivery, not matching simulation.
    # A pair of older logs with neither side tracing damage is inconclusive.
    errors = {
        "wrong_round_results": sum(serial != ready[0] for text in (h, g)
                                   for serial in re.findall(r"Authority (?:host|applied) (\d+) ", text)),
        "damage_without_local_contact": sum(n for path, n in authority["paths"].items()
                                             if path != "contact"),
        "suppressed_local_calls": authority["suppressed"],
        "intermediate_damage_errors": authority["intermediate_errors"],
        "native_health_corrections": authority["native_corrections"],
        "power_gate_overrides": authority["lock_overrides"],
        "power_events_disagree": int(powers[0] != powers[1]),
        "power_repairs": g.count("Pair erase suppressed ") + g.count("Pair erase missing ")
                         + len(re.findall(r"Pair erase \d+ \d \d late", g)),
        "heading_repairs": g.count("Pair heading "),
        "bar_repairs": g.count("Pair bars"),
        "duplicate_samples": len(checks) - len({(row[0], row[1]) for row in checks}),
        "host_damage_errors": sum(authority[k] for k in
                                  ("missing", "unexpected", "different", "duplicates", "warnings")),
        "input_sequence_errors": sum([(t, slot) for t, slot, _ in rows] != expected for rows in inputs),
        "input_disagreements": sum(x != y for x, y in zip(*inputs)),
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
                    and tallies[0] and tallies[1] and shared and checks and clocks
                    and authority["host_steps"] and authority["applied_steps"])
    matched = (complete and not any(errors.values()) and grades[0] == grades[1]
               and tallies[0] == tallies[1] and cooldowns[0] == cooldowns[1]
               and tallies[0][0] == grades[0][1])
    return dict(rounds=ready, grades=grades, tallies=tallies, actor_samples=len(checks),
                powers=powers, different_draw_counts=len(divergent),
                first_different_draw_count=divergent[0] if divergent else None,
                authority=authority, combat=combat_detail(checks), angle_repairs=g.count("Pair heading "),
                input_samples=[len(x) for x in inputs],
                last_sample_tick=last, cpu_samples=len(shared), bar_repairs=g.count("Pair bars"),
                cooldowns_match=cooldowns[0] == cooldowns[1], differences=errors,
                complete=complete, matched_at_logged_precision=matched)


def audit_run(h, g):
    results = [compare(x, y) for x, y in zip(h, g)]
    consistent = bool(results and len(h) == len(g))
    previous = None
    for report in results:
        if not report["complete"]:
            consistent = False
            previous = None
            continue
        serial = int(report["rounds"][0])
        points, tally = map(int, report["tallies"][0])
        if previous and (serial != previous[0] + 1 or previous[1] + points != tally):
            consistent = False
        previous = serial, tally
    return dict(host_rounds=len(h), guest_rounds=len(g), reports=results,
                continuous_host_run=consistent,
                passed=consistent and all(x["matched_at_logged_precision"] for x in results))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    args = parser.parse_args()
    h, g = rounds(args.host), rounds(args.guest)
    result = audit_run(h, g)
    print(json.dumps(result, indent=2))
    if not result["passed"]:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
