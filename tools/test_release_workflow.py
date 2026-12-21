"""Guard the release job dependency contract without additional CI packages.

The workflow uses top-level, two-space job IDs and single-line needs/if
properties. A formatting or control-flow change must update this test
deliberately rather than silently weakening the publication gate.
"""
from pathlib import Path
import re
import unittest


WORKFLOW = Path(__file__).resolve().parents[1] / ".github/workflows/release.yml"


def job_blocks():
    body = WORKFLOW.read_text(encoding="utf-8").split("\njobs:\n", 1)[1]
    parts = re.split(r"(?m)^  ([a-z][a-z0-9-]*):[^\S\n]*$", body)
    return dict(zip(parts[1::2], parts[2::2]))


def field(block, name):
    matches = re.findall(r"(?m)^    " + re.escape(name) + r": ([^\n]+)$", block)
    if len(matches) != 1:
        raise AssertionError(f"Expected exactly one {name} property")
    return matches[0].strip()


class ReleaseGateTests(unittest.TestCase):
    def setUp(self):
        self.jobs = job_blocks()

    def test_parallel_jobs_require_version_gate(self):
        for job in ("host-tests", "build"):
            self.assertEqual(field(self.jobs[job], "needs"), "version")
            self.assertEqual(field(self.jobs[job], "if"),
                             "${{ needs.version.outputs.go == 'true' }}")
            self.assertNotIn("continue-on-error:", self.jobs[job])

    def test_publish_waits_for_all_successful_prerequisites(self):
        publish = self.jobs["release"]
        self.assertEqual(field(publish, "needs"), "[version, host-tests, build]")
        self.assertEqual(field(publish, "if"),
                         "${{ success() && needs.version.outputs.go == 'true' && "
                         "needs.host-tests.result == 'success' && needs.build.result == 'success' }}")
        self.assertNotIn("continue-on-error:", publish)

    def test_ota_and_installer_remain_after_release(self):
        refresh = self.jobs["publish-dist"]
        self.assertEqual(field(refresh, "needs"), "[version, release]")
        self.assertEqual(field(refresh, "if"),
                         "${{ !contains(needs.version.outputs.tag, '-') }}")
        self.assertNotIn("continue-on-error:", refresh)

    def test_reuse_is_only_from_trusted_ci_event(self):
        version = self.jobs["version"]
        gate = field(version, "if")
        for condition in ("github.event.workflow_run.conclusion == 'success'",
                          "github.event.workflow_run.event == 'push'",
                          "github.event.workflow_run.head_branch == 'main'",
                          "github.event.workflow_run.head_repository.full_name == github.repository",
                          "github.event.workflow_run.path == '.github/workflows/ci.yml'"):
            self.assertIn(condition, gate)
        build = self.jobs["build"]
        self.assertIn("if: github.event_name == 'workflow_run'", build)
        self.assertEqual(build.count("if: steps.reuse.outputs.ready != 'true'"), 2)
        self.assertIn("Refuse superseded automatic release", self.jobs["release"])
        self.assertIn("target_commitish: ${{ needs.version.outputs.source }}", self.jobs["release"])

    def test_artifacts_required_from_every_build(self):
        build = self.jobs["build"]
        self.assertIn("if-no-files-found: error", build)
        self.assertIn("name: images-${{ matrix.env }}", build)
        self.assertIn("pattern: images-*", self.jobs["release"])


if __name__ == "__main__":
    unittest.main()
