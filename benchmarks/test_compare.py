"""Exercise the CSV comparison tool through its public command line."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


HEADER = "benchmark,median_ns\n"


class ComparisonTest(unittest.TestCase):
    def compare(self, baseline, current, code, *options):
        with tempfile.TemporaryDirectory() as directory:
            files = [Path(directory, name) for name in ("baseline.csv", "current.csv")]
            for path, data in zip(files, (baseline, current)):
                path.write_text(data, encoding="utf-8")
            result = subprocess.run(
                [sys.executable, str(Path(__file__).with_name("compare.py")),
                 *map(str, files), *options], capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, code, result.stderr)
        self.assertNotIn("Traceback", result.stderr)
        if code == 2:
            self.assertEqual(result.stdout, "")
            self.assertTrue(result.stderr)
        return result

    def test_invalid_data(self):
        self.compare(HEADER, HEADER, 2)
        for data in ("", HEADER, "benchmark\na\n", "median_ns\n10\n", "benchmark,median_ns,median_ns\na,1,2\n"):
            with self.subTest(data=data):
                result = self.compare(HEADER + "a,1\n", data, 2)
                self.assertIn("current.csv", result.stderr)
        for row in ("a", "a,", " ,1", ",1", "a,0", "a,-1", "a,nan", "a,inf",
                    "a,xyz", "a,1,2", "a,1\na,2"):
            with self.subTest(row=row):
                result = self.compare(HEADER + row + "\n", HEADER + "a,1\n", 2)
                self.assertRegex(result.stderr, r"baseline.csv:[23]:")

    def test_different_names(self):
        result = self.compare(HEADER + "a,1\n", HEADER + "b,1\n", 2)
        self.assertIn("missing benchmarks: a", result.stderr)
        self.assertIn("new benchmarks: b", result.stderr)

    def test_threshold(self):
        baseline = HEADER + "a,100\nb,0.1\n"
        equal = "benchmark,median_ns,min_ns\nb,0.105,0.1\na,105,100\n"
        self.assertIn("benchmarks: 2", self.compare(baseline, equal, 0).stdout)
        self.assertIn("a", self.compare(baseline, equal.replace("105,100", "106,100"), 1).stderr)
        self.compare(baseline, equal, 1, "--max-regression-percent", "4.99")
        self.compare(baseline, baseline, 0, "--max-regression-percent", "0")
        for value in ("nan", "inf", "-1"):
            self.compare(baseline, equal, 2, "--max-regression-percent", value)


if __name__ == "__main__":
    unittest.main()
