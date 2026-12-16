import unittest

from audit_odyssey_trace import audit_run, compare


class TraceTests(unittest.TestCase):
    sample = """1, ready after 12 ms
Pair input 1 0 1400 1400 0 0 0 0 0 0 0 0 0
Pair input 1 1 0 0 0 0 0 0 0 0 0 0 0
Pair clock 1 host 1 gaps 0 waits 0
Decision 2 1 target 1 flags 0 0 0 0 xy 0.000 0.000
Pair check 1 1 act 42/42 hp 300/300 error 0.00
Odyssey: grade 1, local points 600, outcome 1
Odyssey: score 600, run 600
"""

    host = sample.replace("Pair clock", "Authority host 1 1 1 1 300.000 300.000 1 0\nPair clock")
    guest = sample.replace("Pair clock", "Authority applied 1 1 1 1 300.000 300.000 contact 1 0\nPair clock")

    def test_matching(self):
        self.assertTrue(compare(self.host, self.guest)["matched_at_logged_precision"])
        self.assertFalse(compare(self.sample, self.sample)["complete"])
        self.assertFalse(compare(self.host.replace("host 1 1 1 1", "host 2 1 1 1"),
                                 self.guest.replace("applied 1 ", "applied 2 "))["matched_at_logged_precision"])

    def test_controller_edges_and_missing_reads(self):
        for a, b in [("1400 1400", "1400 0"), ("input 1 0", "input 1 1"),
                     ("input 1 1", "input 2 1"), ("Pair input", "Lost")]:
            self.assertFalse(compare(self.host, self.guest.replace(a, b))["matched_at_logged_precision"])
        self.assertFalse(compare(*(s.replace("Pair input", "Lost") for s in (self.host, self.guest)))
                         ["matched_at_logged_precision"])

    def test_correction_is_not_a_clean_run(self):
        for a, b in [("contact", "late"), ("contact", "early"),
                     ("Pair clock", "Authority suppressed 1 1 1\nPair clock"),
                     ("Pair clock", "Authority lock 1 1 1 0/1\nPair clock"),
                     ("Pair clock", "Pair heading 1 1 0/1\nPair clock"),
                     ("Pair clock", "Pair bars 1 1\nPair clock"),
                     ("Pair clock", "Pair check 1 1 act 42/42 hp 300/300 error 0.00\nPair clock")]:
            with self.subTest(b=b):
                r = compare(self.host, self.guest.replace(a, b))
                self.assertTrue(r["complete"])
                self.assertEqual(r["authority"]["agreed"], 1)
                self.assertFalse(r["matched_at_logged_precision"])

    def test_intermediate_damage(self):
        host = self.host.replace("1 1 1 1 300.", "1 1 1 1 320.000 330.000 1 0\nAuthority host 1 1 1 2 300.")
        guest = self.guest.replace("1 1 1 1 300.", "1 1 1 2 300.")
        self.assertFalse(compare(host, guest)["matched_at_logged_precision"])
        guest = guest.replace("Pair clock", "Authority intermediate 1 1 1 1 320.000 330.000 1\nPair clock")
        self.assertTrue(compare(host, guest)["matched_at_logged_precision"])
        self.assertFalse(compare(host, guest.replace("320.", "319."))["matched_at_logged_precision"])
        self.assertFalse(compare(host, guest.replace("Pair clock", "Authority correction 1 1 1\nPair clock"))["matched_at_logged_precision"])

    def test_power_event_timing(self):
        events = "Pair erase 5 0 1 native\nPair stop 13 1 34500\n"
        host = self.host.replace("Pair clock", events + "Pair clock")
        guest = self.guest.replace("Pair clock", events + "Pair clock")
        self.assertTrue(compare(host, guest)["matched_at_logged_precision"])
        for a, b in [("native", "late"), ("erase 5", "erase 6"), ("34500", "35000"),
                     ("Pair stop", "Pair erase suppressed 6 0 1\nPair stop")]:
            self.assertFalse(compare(host, guest.replace(a, b))["matched_at_logged_precision"])

    def test_consecutive_tallies(self):
        def second(s, total=1200):
            return (s.replace("1, ready", "2, ready").replace("grade 1,", "grade 2,")
                    .replace("host 1 1 1 1", "host 2 1 1 1").replace("applied 1 ", "applied 2 ")
                    .replace("run 600", f"run {total}"))
        self.assertTrue(audit_run([self.host, second(self.host)], [self.guest, second(self.guest)])["passed"])
        self.assertFalse(audit_run([self.host, second(self.host, 600)],
                                   [self.guest, second(self.guest, 600)])["passed"])
        self.assertFalse(audit_run([self.host, self.host], [self.guest, self.guest])["passed"])
        self.assertFalse(audit_run([self.host, self.host], [self.guest])["passed"])

    def test_mismatching(self):
        for a, b in [("42/42", "1/42"), ("300/300", "301/300"), ("0.00\n", "0.01\n"),
                     ("target 1", "target 2"), ("points 600", "points 450"),
                     ("gaps 0", "gaps 1"), ("run 600", "run 900"), ("ready", "timeout"),
                     ("1, ready", "2, ready"), ("outcome 1", "outcome 0")]:
            with self.subTest(a=a):
                report = compare(self.host, self.guest.replace(a, b))
                self.assertFalse(report["matched_at_logged_precision"])

    def test_drift_by_fighter(self):
        guest = self.sample.replace("Pair check", """Pair heading 1 0 -200/200
Pair check 1 0 act 4/5 hp 299/300 error 0.00
Pair check 2 0 act 4/5 hp 300/300 error 0.00
Pair check 4 0 act 4/5 hp 305/300 error 0.00
Pair check""")
        report = compare(self.sample, guest)
        self.assertEqual(report["angle_repairs"], 1)
        self.assertEqual(report["combat"]["longest_action_mismatch_ticks"], 2)
        self.assertEqual(report["combat"]["first_hp"]["guest"], 299)
        self.assertEqual(report["combat"]["largest_hp_difference"], 5)

    def test_damage_ledger(self):
        host = self.sample.replace("Pair clock", """Authority host 1 3 1 1 42.000 80.000 1 0
Authority host 1 3 1 2 27.000 60.000 1 0
Pair clock""")
        message = "Authority applied 1 3 1 2 27.000 60.000 late 1 0\n"
        guest = self.sample.replace("Pair clock", message + "Pair clock")
        report = compare(host, guest)
        self.assertEqual(report["authority"]["contacts"], 2)
        self.assertEqual(report["authority"]["agreed"], 1)
        self.assertEqual(report["authority"]["paths"], {"late": 1})
        for text in (self.sample, guest.replace("27.000", "28.000"),
                     guest.replace("late 1 0", "late 1 1"),
                     guest.replace(message, message * 2), guest.replace("1 3 1 2", "2 3 1 2")):
            self.assertFalse(compare(host, text)["matched_at_logged_precision"])

    def test_incomplete(self):
        for text in ["", self.sample.split("Odyssey: score")[0], self.sample * 2]:
            self.assertFalse(compare(self.sample, text)["complete"])


if __name__ == "__main__":
    unittest.main()
