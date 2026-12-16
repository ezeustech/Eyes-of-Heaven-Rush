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

    def test_incomplete(self):
        for text in ["", self.sample.split("Odyssey: score")[0], self.sample * 2]:
            self.assertFalse(compare(self.sample, text)["complete"])


if __name__ == "__main__":
    unittest.main()
