import unittest

from audit_odyssey_trace import compare


class TraceTests(unittest.TestCase):
    sample = """1, ready after 12 ms
Pair clock 1 host 1 gaps 0 waits 0
Decision 2 1 target 1 flags 0 0 0 0 xy 0.000 0.000
Pair check 1 1 act 42/42 hp 300/300 error 0.00
Odyssey: grade 1, local points 600, outcome 1
Odyssey: score 600, run 600
"""

    def test_matching(self):
        self.assertTrue(compare(self.sample, self.sample)["matched_at_logged_precision"])

    def test_mismatching(self):
        for a, b in [("42/42", "1/42"), ("300/300", "301/300"), ("0.00\n", "0.01\n"),
                     ("target 1", "target 2"), ("points 600", "points 450"),
                     ("gaps 0", "gaps 1"), ("run 600", "run 900"), ("ready", "timeout"),
                     ("1, ready", "2, ready"), ("outcome 1", "outcome 0")]:
            with self.subTest(a=a):
                report = compare(self.sample, self.sample.replace(a, b))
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
