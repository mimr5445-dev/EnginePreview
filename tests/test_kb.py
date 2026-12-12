import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1]


def run(args, cwd, env=None, check=True):
    proc = subprocess.run(args, cwd=cwd, env=env, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if check and proc.returncode != 0:
        raise AssertionError(
            f"command failed: {' '.join(map(str, args))}\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}")
    return proc


class KnowledgeSystemTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / "project"
        self.root.mkdir()
        (self.root / "tools").mkdir()
        shutil.copy2(SOURCE / "tools" / "kb.py", self.root / "tools" / "kb.py")
        for folder in ("tasks", "results", "failures", "notes", "ideas", "skills"):
            (self.root / "docs" / "knowledge" / folder).mkdir(parents=True, exist_ok=True)
        (self.root / "docs" / "knowledge" / "project.json").write_text(
            '{"name":"test","default_branch":"main","version":"1.2.3"}\n',
            encoding="utf-8")
        (self.root / "docs" / "knowledge" / "LEDGER.md").write_text(
            "# السجل الزمني\n\n", encoding="utf-8")
        self.env = os.environ.copy()
        self.env["KB_NOW"] = "2026-12-12T03:00:00+00:00"
        self.env["KB_DATE"] = "2026-12-12"
        run(["git", "init", "-b", "main"], self.root, self.env)
        run(["git", "config", "user.email", "agent@example.test"], self.root, self.env)
        run(["git", "config", "user.name", "Test Agent"], self.root, self.env)
        self.remote = Path(self.tmp.name) / "remote.git"
        run(["git", "init", "--bare", str(self.remote)], self.root, self.env)
        run(["git", "remote", "add", "origin", str(self.remote)], self.root, self.env)
        run(["git", "add", "."], self.root, self.env)
        run(["git", "commit", "-m", "initial"], self.root, self.env)
        run(["git", "push", "-u", "origin", "main"], self.root, self.env)

    def tearDown(self):
        self.tmp.cleanup()

    def kb(self, *args, check=True):
        return run(["python3", "tools/kb.py", *args], self.root, self.env, check=check)

    def git(self, *args, check=True):
        return run(["git", *args], self.root, self.env, check=check)

    def new_task(self, tid="T-001", title="مهمة اختبار", depends=""):
        self.kb("task", "new", "--id", tid, "--title", title,
                "--goal", "هدف", "--acceptance", "قبول", "--depends", depends,
                "--author", "tester")
        self.git("add", ".")
        self.git("commit", "-m", f"add {tid}")
        self.git("push")

    def complete_result(self, tid, title="مهمة اختبار"):
        path = self.root / "docs" / "knowledge" / "results" / f"{tid}.md"
        path.write_text(f"""# نتيجة {tid}: {title}

## الناتج
نُفذ السلوك المطلوب.

## الإصدار والتسليم
- إصدار التطوير: `1.2.3+{tid}.test`
- الفرع/PR: اختبار محلي
- الدمج: تلقائي بعد النجاح

## الملفات المتأثرة
- ملف الاختبار

## الخطوات المنفذة
1. أُعد الاختبار.
2. شُغّل ونُظر في النتيجة.

## الأدلة
- `python3 tools/kb.py check`

## المشكلات
- لا يوجد.

## ماذا يبني عليه التالي
- المهمة المعتمدة على هذه النتيجة.

## الدروس
- الاختبار يمنع الانحدار.
""", encoding="utf-8")

    def test_claim_is_pushed_before_start_and_first_push_wins(self):
        self.new_task()
        self.kb("task", "claim", "T-001", "--agent", "agent-a")
        local_head = self.git("rev-parse", "HEAD").stdout.strip()
        remote_head = run(["git", "--git-dir", str(self.remote), "rev-parse", "main"],
                          self.root, self.env).stdout.strip()
        self.assertEqual(local_head, remote_head)
        self.kb("task", "start", "T-001", "--agent", "agent-a")
        task = self.kb("task", "list")
        self.assertIn("in_progress", task.stdout)

        clone = Path(self.tmp.name) / "clone"
        run(["git", "clone", "--branch", "main", str(self.remote), str(clone)], self.root, self.env)
        run(["git", "config", "user.email", "b@example.test"], clone, self.env)
        run(["git", "config", "user.name", "Agent B"], clone, self.env)
        # أعد clone إلى حالة ما قبل الاستلام لاختبار تصادم الدفع.
        run(["git", "reset", "--hard", "HEAD~1"], clone, self.env)
        proc = run(["python3", "tools/kb.py", "task", "claim", "T-001", "--agent", "agent-b"],
                   clone, self.env, check=False)
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("فشل push", proc.stderr)

    def test_no_push_claim_cannot_start(self):
        self.new_task()
        self.kb("task", "claim", "T-001", "--agent", "agent-a", "--no-push")
        proc = self.kb("task", "start", "T-001", "--agent", "agent-a", check=False)
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("غير منشور", proc.stderr)

    def test_complete_requires_delivery_sections_and_unlocks_dependents(self):
        self.new_task("T-001", "الأولى")
        self.new_task("T-002", "الثانية", depends="T-001")
        self.kb("task", "claim", "T-001", "--agent", "agent-a")
        result = self.root / "docs" / "knowledge" / "results" / "T-001.md"
        result.write_text("""# نتيجة T-001: الأولى

## الناتج
…

## الملفات المتأثرة
…

## الأدلة
…

## المشكلات
…

## ماذا يبني عليه التالي
…

## الدروس
- …
""", encoding="utf-8")
        failed = self.kb("task", "complete", "T-001", "--agent", "agent-a", check=False)
        self.assertNotEqual(failed.returncode, 0)
        self.assertIn("الإصدار والتسليم", failed.stdout)

        self.complete_result("T-001", "الأولى")
        self.kb("task", "complete", "T-001", "--agent", "agent-a")
        self.kb("check")
        board = self.kb("task", "board")
        self.assertIn("| T-001 | الأولى | done |", board.stdout)
        self.assertIn("| T-002 | الثانية | todo |", board.stdout)
        ledger = (self.root / "docs" / "knowledge" / "LEDGER.md").read_text(encoding="utf-8")
        self.assertIn("| ready | T-002 |", ledger)
        self.assertIn("متاحة للتطوير", ledger)
        text = result.read_text(encoding="utf-8")
        self.assertIn("## المهام المفتوحة بعد هذا", text)
        self.assertIn("T-002", text)


if __name__ == "__main__":
    unittest.main()
