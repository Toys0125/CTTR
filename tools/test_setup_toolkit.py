"""Offline regression checks for the public submodule / patched runtime split."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import setup_toolkit


def git(repo, *args):
    return subprocess.check_output(
        ["git", "-C", str(repo), "-c", "user.name=Toolkit Test",
         "-c", "user.email=toolkit@example.invalid", "-c", "commit.gpgsign=false", *args],
        stderr=subprocess.PIPE,
    )


class ToolkitSetupTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.storage = tempfile.TemporaryDirectory(prefix="cttr-toolkit-tests-")
        cls.directory = Path(cls.storage.name)
        cls.upstream = cls.directory / "upstream"
        cls.upstream.mkdir()
        git(cls.upstream, "init")
        (cls.upstream / "runtime.c").write_text("int runtime = 1;\n", encoding="utf-8")
        git(cls.upstream, "add", ".")
        git(cls.upstream, "commit", "-m", "Public baseline")
        cls.base = git(cls.upstream, "rev-parse", "HEAD").decode().strip()
        integration = cls.directory / "integration"
        git(cls.directory, "clone", str(cls.upstream), str(integration))
        (integration / "runtime.c").write_text("int runtime = 2;\n", encoding="utf-8")
        git(integration, "add", ".")
        git(integration, "commit", "-m", "Local runtime fix")
        cls.target = git(integration, "rev-parse", "HEAD").decode().strip()
        cls.metadata = git(integration, "cat-file", "commit", cls.target)
        cls.diff = git(integration, "diff", "--binary", "--full-index", cls.base, cls.target)

    @classmethod
    def tearDownClass(cls):
        cls.storage.cleanup()

    def setUp(self):
        self.work = tempfile.TemporaryDirectory(prefix="project-", dir=self.directory)
        self.root = Path(self.work.name)
        git(self.root, "init")
        (self.root / ".gitignore").write_text(".toolkit/\n", encoding="utf-8")
        git(self.root, "clone", str(self.upstream), str(self.root / "xboxrecomp"))
        git(self.root, "add", ".gitignore")
        git(self.root, "update-index", "--add", "--cacheinfo", f"160000,{self.base},xboxrecomp")
        git(self.root, "commit", "-m", "Pin public baseline")
        self.patches = self.root / ".git" / "test-patches"
        self.patches.mkdir()
        (self.patches / "runtime.patch").write_bytes(self.diff)
        (self.patches / "runtime.commit").write_bytes(self.metadata)
        manifest = dict(upstream=str(self.upstream), base=self.base, target=self.target,
                        commits=[dict(commit=self.target, patch="runtime.patch", metadata="runtime.commit")])
        (self.patches / "series.json").write_text(json.dumps(manifest), encoding="utf-8")
        self.toolkit = self.root / ".toolkit" / "xboxrecomp"
        self.addCleanup(self.work.cleanup)

    def recover(self, toolkit=None):
        with patch.object(setup_toolkit, "ROOT", self.root), \
             patch.object(setup_toolkit, "PATCHES", self.patches), redirect_stdout(io.StringIO()):
            setup_toolkit.recover(toolkit or self.toolkit)

    def test_recovery_keeps_public_submodule_and_parent_clean(self):
        self.recover()
        self.recover()
        self.assertEqual(git(self.toolkit, "rev-parse", "HEAD").decode().strip(), self.target)
        self.assertEqual(git(self.root / "xboxrecomp", "rev-parse", "HEAD").decode().strip(), self.base)
        self.assertEqual((self.toolkit / "runtime.c").read_text(), "int runtime = 2;\n")
        self.assertEqual(git(self.root, "status", "--porcelain"), b"")
        git(self.toolkit, "fsck", "--strict")

    def test_setup_refuses_to_patch_the_public_submodule(self):
        with self.assertRaisesRegex(ValueError, "public baseline"):
            self.recover(self.root / "xboxrecomp")
        self.assertEqual(git(self.root, "status", "--porcelain"), b"")

    def test_mismatched_pin_is_rejected_before_cloning(self):
        git(self.root, "update-index", "--cacheinfo", f"160000,{self.target},xboxrecomp")
        with self.assertRaisesRegex(ValueError, "Submodule pin"):
            self.recover()
        self.assertFalse(self.toolkit.exists())

    def test_local_edits_are_preserved_when_a_switch_is_required(self):
        self.recover()
        git(self.toolkit, "checkout", "--detach", self.base)
        source = self.toolkit / "runtime.c"
        source.write_text("int local_edit = 3;\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "tracked edits"):
            self.recover()
        self.assertEqual(source.read_text(), "int local_edit = 3;\n")
        self.assertEqual(git(self.toolkit, "rev-parse", "HEAD").decode().strip(), self.base)

    def test_corrupt_patch_cannot_publish_a_different_runtime(self):
        (self.patches / "runtime.patch").write_bytes(self.diff.replace(b"+int runtime = 2;", b"+int runtime = 9;"))
        with self.assertRaisesRegex(ValueError, "Tree mismatch"):
            self.recover()
        self.assertEqual(git(self.toolkit, "rev-parse", "HEAD").decode().strip(), self.base)


if __name__ == "__main__":
    unittest.main()
