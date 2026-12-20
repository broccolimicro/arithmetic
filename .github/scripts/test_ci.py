import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import issues
import regressions


class RegressionTests(unittest.TestCase):
    def test_gate(self):
        base = {"a": "passed", "b": "failed"}
        self.assertFalse(regressions.compare(base, dict(base, c="failed")))
        self.assertFalse(regressions.compare(base, dict(base, b="passed")))
        self.assertTrue(regressions.compare(base, {"a": "failed", "b": "passed"}))
        self.assertTrue(regressions.compare(base, {"b": "failed"}))
        self.assertTrue(regressions.compare(base, dict(base, a="skipped")))
        self.assertTrue(regressions.compare(base, {"a": "passed"}))

    def test_successors_must_pass(self):
        for old, new in regressions.SUCCESSORS.items():
            self.assertFalse(regressions.compare({old: "passed"}, {new: "passed"}))
            self.assertTrue(regressions.compare({old: "passed"}, {new: "failed"}))

    def test_runner_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory) / "results.xml"
            report.write_text('<testsuites tests="1" failures="0" errors="0"><testsuite>'
                              '<testcase name="a" classname="s" status="run" result="completed"/>'
                              '</testsuite></testsuites>')
            for status in (1, -11):
                with self.assertRaises(ValueError):
                    regressions.results(report, status)


class TrackerTests(unittest.TestCase):
    def test_duplicate(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "TODO"
            path.write_text("[ ] TASK001  One\n[ ] TASK001  Two\n")
            with self.assertRaises(ValueError):
                list(issues.entries(path))

    @patch("issues.time.sleep")
    @patch("issues.api")
    def test_sync(self, api, sleep):
        fields = {"title": "[A01] Title", "body": "<!-- arithmetic:A01 -->\nDescription"}
        wanted = {"A01": fields}
        endpoint = "repos/org/repo/issues"
        api.return_value = [[]]
        issues.sync("org/repo", wanted)
        api.assert_called_with(endpoint, fields, "POST")
        existing = dict(fields, number=12, state="open", user={"login": "github-actions[bot]"})
        api.reset_mock()
        api.return_value = [[], [existing]]
        issues.sync("org/repo", wanted)
        self.assertEqual(api.call_count, 1)
        existing.update(state="closed", title="Previous title")
        issues.sync("org/repo", wanted)
        api.assert_called_with(endpoint + "/12", dict(fields, state="open"), "PATCH")


if __name__ == "__main__":
    unittest.main()
